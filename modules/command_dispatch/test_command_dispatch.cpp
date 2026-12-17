#include <cstring>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

extern "C" {
#include "command_dispatch.h"
}

namespace {

typedef struct {
  bool led_on;
  bool pwm_enabled;
  std::string log;
} device_t;

int led_cmd(int argc, char *argv[], void *ctx) {
  (void)argc;
  auto *dev = static_cast<device_t *>(ctx);
  dev->led_on = (std::strcmp(argv[1], "on") == 0);
  dev->log += "led ";
  return 0;
}

int pwm_cmd(int argc, char *argv[], void *ctx) {
  (void)argc;
  auto *dev = static_cast<device_t *>(ctx);
  dev->pwm_enabled = (std::strcmp(argv[1], "on") == 0);
  dev->log += "pwm ";
  return 0;
}

int status_cmd(int argc, char *argv[], void *ctx) {
  (void)argc;
  auto *dev = static_cast<device_t *>(ctx);
  dev->log += "status ";
  return 0;
}

// Logs every argv entry and whether argv[argc] is NULL; returns argc.
int echo_cmd(int argc, char *argv[], void *ctx) {
  auto *dev = static_cast<device_t *>(ctx);
  for (int i = 0; i < argc; i++) {
    dev->log += argv[i];
    dev->log += "|";
  }
  dev->log += (argv[argc] == nullptr) ? "NULL" : "NOT-NULL";
  return argc;
}

constexpr cd_command_t kShell[] = {
    // name, handler, min_args, max_args, help
    {"led", led_cmd, 1, 1, "led on|off"},
    {"pwm", pwm_cmd, 1, 1, "pwm on|off"},
    {"status", status_cmd, 0, 0, "status"},
};

// Feeds every byte of s (len bytes, so '\0' can be included) and returns the
// result of the last one; every earlier byte must return CD_PENDING.
cd_result_t feed(cd_t *cd, const char *s, size_t len, int *ret) {
  cd_result_t r = CD_PENDING;
  for (size_t i = 0; i < len; i++) {
    r = cd_feed(cd, static_cast<uint8_t>(s[i]), ret);
    if (i + 1 < len) {
      EXPECT_EQ(r, CD_PENDING) << "byte " << i;
    }
  }
  return r;
}

cd_result_t feed(cd_t *cd, const char *s, int *ret) {
  return feed(cd, s, std::strlen(s), ret);
}

class CommandDispatchTest : public ::testing::Test {
protected:
  cd_t cd{};
  char line[32]{};
  device_t dev{};

  void SetUp() override {
    ASSERT_TRUE(
        cd_init(&cd, kShell, std::size(kShell), line, sizeof line, &dev));
  }
};

class CdFind : public CommandDispatchTest {};
class CdDispatch : public CommandDispatchTest {};
class CdReset : public CommandDispatchTest {};
class CdFeed : public CommandDispatchTest {};

TEST(CdInit, RejectsEmptyName) {
  const cd_command_t bad[] = {{"", led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNullName) {
  const cd_command_t bad[] = {{nullptr, led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNameWithSpace) {
  const cd_command_t bad[] = {{"led on", led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNameWithTab) {
  const cd_command_t bad[] = {{"led\t", led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNameWithNewline) {
  const cd_command_t bad[] = {{"led\n", led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNameWithCarriageReturn) {
  const cd_command_t bad[] = {{"led\r", led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNullHandler) {
  const cd_command_t bad[] = {{"led", nullptr, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsMinAboveMax) {
  const cd_command_t bad[] = {{"led", led_cmd, 2, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsMaxArgsAtLimit) {
  const cd_command_t bad[] = {{"led", led_cmd, 1, CD_MAX_TOKENS, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, AcceptsMaxArgsJustBelowLimit) {
  const cd_command_t ok[] = {{"led", led_cmd, 1, CD_MAX_TOKENS - 1, nullptr}};
  cd_t cd;
  char line[32];

  EXPECT_TRUE(cd_init(&cd, ok, std::size(ok), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, &ok[0]);
}

TEST(CdInit, RejectsNullNameInLaterRow) {
  // Row 0 is valid; the duplicate check must not strcmp() row 1's NULL name.
  const cd_command_t bad[] = {{"led", led_cmd, 1, 1, nullptr},
                              {nullptr, led_cmd, 1, 1, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsDuplicateNames) {
  const cd_command_t bad[] = {{"led", led_cmd, 1, 1, nullptr},
                              {"led", led_cmd, 0, 0, nullptr}};
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, bad, std::size(bad), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNullCd) {
  char line[32];

  EXPECT_FALSE(
      cd_init(nullptr, kShell, std::size(kShell), line, sizeof line, nullptr));
}

TEST(CdInit, RejectsNullTable) {
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, nullptr, 1u, line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsNullLine) {
  cd_t cd;
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, kShell, std::size(kShell), nullptr, 32u, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsZeroCount) {
  cd_t cd;
  char line[32];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(cd_init(&cd, kShell, 0u, line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, RejectsTinyLineBuffer) {
  // One byte holds only the NUL: no room for even a one-character command.
  cd_t cd;
  char line[1];
  std::memset(&cd, 0xAA, sizeof cd); // so "zeroed" is really checked

  EXPECT_FALSE(
      cd_init(&cd, kShell, std::size(kShell), line, sizeof line, nullptr));
  EXPECT_EQ(cd.table, nullptr);
}

TEST(CdInit, AcceptsMinimalLineBuffer) {
  cd_t cd;
  char line[2];

  EXPECT_TRUE(
      cd_init(&cd, kShell, std::size(kShell), line, sizeof line, nullptr));
  EXPECT_EQ(cd.line_size, 2u);
}

TEST(CdInit, AcceptsValidTable) {
  cd_t cd;
  char line[32];
  device_t dev{};
  std::memset(&cd, 0xAA, sizeof cd); // so every field is really set

  ASSERT_TRUE(cd_init(&cd, kShell, std::size(kShell), line, sizeof line, &dev));
  EXPECT_EQ(cd.table, &kShell[0]);
  EXPECT_EQ(cd.count, std::size(kShell));
  EXPECT_EQ(cd.line, &line[0]);
  EXPECT_EQ(cd.line_size, sizeof line);
  EXPECT_EQ(cd.ctx, &dev);
  EXPECT_EQ(cd.len, 0u);
  EXPECT_FALSE(cd.discarding);
  EXPECT_FALSE(cd.last_cr);
}

TEST_F(CdFind, FindsKnownName) { EXPECT_EQ(cd_find(&cd, "led"), &kShell[0]); }

TEST_F(CdFind, FindsLastRow) { EXPECT_EQ(cd_find(&cd, "status"), &kShell[2]); }

TEST_F(CdFind, UnknownNameReturnsNull) {
  EXPECT_EQ(cd_find(&cd, "fan"), nullptr);
}

TEST_F(CdFind, IsCaseSensitive) { EXPECT_EQ(cd_find(&cd, "LED"), nullptr); }

TEST_F(CdFind, PrefixDoesNotMatch) {
  EXPECT_EQ(cd_find(&cd, "le"), nullptr);
  EXPECT_EQ(cd_find(&cd, "leds"), nullptr);
}

TEST_F(CdFind, EmptyNameReturnsNull) { EXPECT_EQ(cd_find(&cd, ""), nullptr); }

TEST_F(CdFind, NullNameReturnsNull) {
  EXPECT_EQ(cd_find(&cd, nullptr), nullptr);
}

TEST_F(CdFind, NullCdReturnsNull) {
  EXPECT_EQ(cd_find(nullptr, "led"), nullptr);
}

TEST_F(CdFind, UninitializedCdReturnsNull) {
  cd_t uninit{};
  uninit.count =
      1u; // table is NULL: only the table check prevents a NULL dereference
  EXPECT_EQ(cd_find(&uninit, "led"), nullptr);
}

TEST_F(CdDispatch, RunsHandlerWithArgs) {
  char input[] = "led on";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdDispatch, IgnoresExtraWhitespace) {
  char input[] = " \tled \t on ";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdDispatch, ZeroArgCommand) {
  char input[] = "status";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "status ");
}

TEST_F(CdDispatch, EmptyLineIsEmpty) {
  char input[] = "";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_EMPTY);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, WhitespaceOnlyIsEmpty) {
  char input[] = " \t ";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_EMPTY);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, UnknownCommand) {
  char input[] = "blink";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_UNKNOWN);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, NameIsCaseSensitive) {
  char input[] = "LED on";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_UNKNOWN);
  EXPECT_FALSE(dev.led_on);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, TooFewArgs) {
  char input[] = "led";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_BAD_ARGC);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, TooManyArgs) {
  char input[] = "led on off";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_BAD_ARGC);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, ArgsToZeroArgCommand) {
  char input[] = "status now";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_BAD_ARGC);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, MaxTokensIsAccepted) {
  // CD_MAX_TOKENS (8) tokens: the tokenizer accepts them, so the row's own
  // argc limit is what rejects the line.
  char input[] = "led a b c d e f g";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_BAD_ARGC);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, TooManyTokens) {
  // CD_MAX_TOKENS + 1 tokens.
  char input[] = "led a b c d e f g h";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_TOO_MANY_TOKENS);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, PassesArgcAndNullTerminatedArgv) {
  const cd_command_t echo[] = {{"echo", echo_cmd, 0, 7, nullptr}};
  cd_t ecd;
  char eline[32];
  ASSERT_TRUE(cd_init(&ecd, echo, std::size(echo), eline, sizeof eline, &dev));

  char input[] = "echo a  b\tc";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&ecd, input, &ret), CD_OK);
  EXPECT_EQ(ret, 4); // echo_cmd returns argc
  EXPECT_EQ(dev.log, "echo|a|b|c|NULL");
}

TEST_F(CdDispatch, MaxTokensRunsHandler) {
  const cd_command_t echo[] = {{"echo", echo_cmd, 0, 7, nullptr}};
  cd_t ecd;
  char eline[32];
  ASSERT_TRUE(cd_init(&ecd, echo, std::size(echo), eline, sizeof eline, &dev));

  char input[] = "echo 1 2 3 4 5 6 7";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&ecd, input, &ret), CD_OK);
  EXPECT_EQ(ret, 8);
  EXPECT_EQ(dev.log, "echo|1|2|3|4|5|6|7|NULL");
}

TEST_F(CdDispatch, PassesCtxToHandler) {
  const cd_command_t echo[] = {{"echo", echo_cmd, 0, 7, nullptr}};
  device_t other{};
  cd_t ecd;
  char eline[32];
  ASSERT_TRUE(
      cd_init(&ecd, echo, std::size(echo), eline, sizeof eline, &other));

  char input[] = "echo";

  EXPECT_EQ(cd_dispatch(&ecd, input, nullptr), CD_OK);
  EXPECT_EQ(other.log, "echo|NULL");
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, StripsLineEndingLf) {
  char input[] = "led on\n";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdDispatch, StripsLineEndingCr) {
  char input[] = "led on\r";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdDispatch, StripsLineEndingCrLf) {
  char input[] = "led on\r\n";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdDispatch, StripsLineEndingLfCr) {
  char input[] = "led on\n\r";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdDispatch, LineEndingOnlyIsEmpty) {
  char input[] = "\r\n";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_EMPTY);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdDispatch, HandlerRetUntouchedOnError) {
  char input[] = "blink";
  int ret = 42;

  EXPECT_EQ(cd_dispatch(&cd, input, &ret), CD_UNKNOWN);
  EXPECT_EQ(ret, 42);
}

TEST_F(CdDispatch, NullHandlerRetIsAllowed) {
  char input[] = "led on";

  EXPECT_EQ(cd_dispatch(&cd, input, nullptr), CD_OK);
  EXPECT_TRUE(dev.led_on);
}

TEST_F(CdDispatch, NullCdIsError) {
  char input[] = "led on";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(nullptr, input, &ret), CD_ERROR);
  EXPECT_EQ(ret, -1);
}

TEST_F(CdDispatch, NullLineIsError) {
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&cd, nullptr, &ret), CD_ERROR);
  EXPECT_EQ(ret, -1);
}

TEST_F(CdDispatch, UninitializedCdIsError) {
  cd_t zero{};
  zero.count = 1; // only the table == NULL check prevents a crash
  char input[] = "led on";
  int ret = -1;

  EXPECT_EQ(cd_dispatch(&zero, input, &ret), CD_ERROR);
  EXPECT_EQ(ret, -1);
}

TEST_F(CdReset, ClearsPartialLine) {
  // No cd_feed() yet, so stage a partial line by hand.
  cd.len = 5;
  cd.discarding = true;
  cd.last_cr = true;

  cd_reset(&cd);

  EXPECT_EQ(cd.len, 0u);
  EXPECT_FALSE(cd.discarding);
  EXPECT_FALSE(cd.last_cr);
}

TEST_F(CdReset, KeepsBinding) {
  cd.len = 5;
  cd.discarding = true;
  cd.last_cr = true;

  cd_reset(&cd);

  EXPECT_EQ(cd.table, kShell);
  EXPECT_EQ(cd.count, std::size(kShell));
  EXPECT_EQ(cd.line, line);
  EXPECT_EQ(cd.line_size, sizeof line);
  EXPECT_EQ(cd.ctx, &dev);

  char input[] = "led on";
  EXPECT_EQ(cd_dispatch(&cd, input, nullptr), CD_OK);
  EXPECT_TRUE(dev.led_on);
}

TEST_F(CdReset, FreshCdIsUnchanged) {
  cd_reset(&cd);

  EXPECT_EQ(cd.len, 0u);
  EXPECT_FALSE(cd.discarding);
  EXPECT_FALSE(cd.last_cr);
  EXPECT_EQ(cd.table, kShell);
}

TEST_F(CdReset, NullCdIsSafe) {
  cd_reset(nullptr); // not crashing is the check
}

TEST_F(CdReset, UninitializedCdIsSafe) {
  cd_t zero{};
  zero.len = 3;
  zero.last_cr = true;

  cd_reset(&zero);

  EXPECT_EQ(zero.len, 0u);
  EXPECT_FALSE(zero.last_cr);
  EXPECT_EQ(zero.table, nullptr);
  EXPECT_EQ(zero.line, nullptr);
}

TEST_F(CdFeed, MidLineIsPending) {
  int ret = -1;

  EXPECT_EQ(cd_feed(&cd, 'l', &ret), CD_PENDING);
  EXPECT_EQ(cd_feed(&cd, 'e', &ret), CD_PENDING);
  EXPECT_EQ(cd.len, 2u);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdFeed, DispatchesOnLf) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\n", &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(ret, 0);
  EXPECT_EQ(dev.log, "led ");
  EXPECT_EQ(cd.len, 0u);
}

TEST_F(CdFeed, DispatchesOnCr) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\r", &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdFeed, CrLfIsOneLine) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\r", &ret), CD_OK);
  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_PENDING);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdFeed, LfCrIsTwoLineEndings) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\n", &ret), CD_OK);
  EXPECT_EQ(cd_feed(&cd, '\r', &ret), CD_EMPTY);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdFeed, CrCrIsTwoLineEndings) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\r", &ret), CD_OK);
  EXPECT_EQ(cd_feed(&cd, '\r', &ret), CD_EMPTY);
}

TEST_F(CdFeed, EmptyLineIsEmpty) {
  int ret = -1;

  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_EMPTY);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdFeed, ReturnsDispatchResult) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "blink\n", &ret), CD_UNKNOWN);
  EXPECT_EQ(feed(&cd, "led\n", &ret), CD_BAD_ARGC);
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
}

TEST_F(CdFeed, LinesInARow) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\r", &ret), CD_OK);
  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_PENDING); // end of "\r\n"
  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_EMPTY);   // a real blank line
  EXPECT_EQ(feed(&cd, "pwm on\n", &ret), CD_OK);
  EXPECT_EQ(feed(&cd, "status\r", &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_TRUE(dev.pwm_enabled);
  EXPECT_EQ(dev.log, "led pwm status ");
}

TEST_F(CdFeed, PassesHandlerReturn) {
  const cd_command_t echo[] = {{"echo", echo_cmd, 0, 7, nullptr}};
  cd_t ecd;
  char eline[32];
  ASSERT_TRUE(cd_init(&ecd, echo, std::size(echo), eline, sizeof eline, &dev));
  int ret = -1;

  EXPECT_EQ(feed(&ecd, "echo a b\n", &ret), CD_OK);
  EXPECT_EQ(ret, 3);
  EXPECT_EQ(dev.log, "echo|a|b|NULL");
}

TEST_F(CdFeed, NulBytesAreDropped) {
  const char in[] = "le\0d o\0n\n";
  int ret = -1;

  EXPECT_EQ(feed(&cd, in, sizeof in - 1, &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdFeed, CrNulLfIsOneLineEnding) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led on\r", &ret), CD_OK);
  EXPECT_EQ(cd_feed(&cd, '\0', &ret), CD_PENDING);
  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_PENDING);
  EXPECT_EQ(dev.log, "led ");
}

TEST_F(CdFeed, LongestLineFits) {
  // line[32] holds 31 bytes plus the NUL.
  std::string in = "led on" + std::string(25, ' ');
  ASSERT_EQ(in.size(), sizeof line - 1);
  in += '\n';
  int ret = -1;

  EXPECT_EQ(feed(&cd, in.c_str(), &ret), CD_OK);
  EXPECT_TRUE(dev.led_on);
}

TEST_F(CdFeed, OverlongLineIsDiscarded) {
  std::string in = "led on" + std::string(26, ' ');
  ASSERT_EQ(in.size(), sizeof line);
  in += '\n';
  int ret = -1;

  EXPECT_EQ(feed(&cd, in.c_str(), &ret), CD_OVERFLOW);
  EXPECT_FALSE(dev.led_on); // never run truncated
  EXPECT_EQ(ret, -1);
  EXPECT_EQ(dev.log, "");
  EXPECT_FALSE(cd.discarding);
  EXPECT_EQ(cd.len, 0u);
}

TEST_F(CdFeed, RecoversAfterOverflow) {
  std::string in = std::string(40, 'x') + "\n";
  int ret = -1;

  EXPECT_EQ(feed(&cd, in.c_str(), &ret), CD_OVERFLOW);
  EXPECT_EQ(feed(&cd, "status\n", &ret), CD_OK);
  EXPECT_EQ(dev.log, "status ");
}

TEST_F(CdFeed, OverflowEndingWithCrLfIsOneLineEnding) {
  std::string in = std::string(40, 'x') + "\r";
  int ret = -1;

  EXPECT_EQ(feed(&cd, in.c_str(), &ret), CD_OVERFLOW);
  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_PENDING);
  EXPECT_EQ(feed(&cd, "status\n", &ret), CD_OK);
  EXPECT_EQ(dev.log, "status ");
}

TEST_F(CdFeed, ResetDropsPartialLine) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "led o", &ret), CD_PENDING);
  cd_reset(&cd);
  EXPECT_EQ(feed(&cd, "status\n", &ret), CD_OK);
  EXPECT_EQ(dev.log, "status ");
}

TEST_F(CdFeed, ResetEndsDiscarding) {
  std::string in(40, 'x');
  int ret = -1;

  EXPECT_EQ(feed(&cd, in.c_str(), &ret), CD_PENDING);
  EXPECT_TRUE(cd.discarding);
  cd_reset(&cd);
  EXPECT_EQ(feed(&cd, "status\n", &ret), CD_OK);
  EXPECT_EQ(dev.log, "status ");
}

TEST_F(CdFeed, ResetForgetsCr) {
  int ret = -1;

  EXPECT_EQ(feed(&cd, "status\r", &ret), CD_OK);
  cd_reset(&cd);
  // Not the second half of "\r\n" any more: a new, empty line.
  EXPECT_EQ(cd_feed(&cd, '\n', &ret), CD_EMPTY);
}

TEST_F(CdFeed, NullCdIsError) {
  int ret = -1;

  EXPECT_EQ(cd_feed(nullptr, 'x', &ret), CD_ERROR);
  EXPECT_EQ(ret, -1);
}

TEST_F(CdFeed, UninitializedCdIsError) {
  cd_t zero{};
  zero.count = 1;
  zero.line = line;
  zero.line_size = sizeof line; // only the table == NULL check stops it
  int ret = -1;

  EXPECT_EQ(cd_feed(&zero, 'x', &ret), CD_ERROR);
  EXPECT_EQ(cd_feed(&zero, '\n', &ret), CD_ERROR);
  EXPECT_EQ(zero.len, 0u);
  EXPECT_EQ(ret, -1);
}

} // namespace
