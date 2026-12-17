/**
 * @file command_dispatch.h
 * @brief Text command dispatcher over a caller-supplied const command table.
 *
 * A line such as "led on 3" is split in place into argc/argv, argv[0] is
 * looked up by name in the table, the argument count is checked against the
 * row's limits, and the row's handler runs. A small line builder, cd_feed(),
 * turns a byte stream (e.g. drained from a ring buffer) into lines. The table
 * and the line buffer are caller-owned; the table can live in flash; nothing
 * is allocated. See README.md for the rationale.
 *
 * Contract:
 *
 * - Not ISR-safe or thread-safe. Feed from the main loop, not from the ISR
 *   that fills the ring buffer.
 * - No re-entrant calls: handlers must not call cd_feed() or cd_dispatch() on
 *   the same dispatcher.
 * - Names match exactly and are case-sensitive. Lookup is a linear search, top
 *   to bottom; cd_init() rejects duplicate names.
 * - Tokens are separated by runs of spaces, tabs, '\r' and '\n', so a line
 *   passed to cd_dispatch() may keep its line ending ("led on\r\n" works).
 *   No quoting or escapes.
 * - argv[0] is the command name. min_args / max_args count the arguments after
 *   it, and are checked before the handler runs. argv[argc] is NULL.
 * - argv points into the line, which cd_dispatch() modifies. The pointers are
 *   valid only during the handler call.
 * - Lines end at '\r', '\n' or "\r\n" (one line, not two). '\0' bytes are
 *   dropped.
 * - A line that does not fit in the buffer is discarded up to its line ending
 *   and reported as CD_OVERFLOW; it never runs truncated.
 * - Every function is NULL-safe. The help text is never read by the module.
 */

#ifndef TETZONTLI_COMMAND_DISPATCH_H
#define TETZONTLI_COMMAND_DISPATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Most tokens in one line, command name included. Override at build time. */
#ifndef CD_MAX_TOKENS
#define CD_MAX_TOKENS 8u
#endif

/** Handler; the return value is passed back to the caller untouched. */
typedef int (*cd_handler_fn)(int argc, char *argv[], void *ctx);

/** One command table row. */
typedef struct {
  const char *name;      /**< Command word; non-empty, no whitespace. */
  cd_handler_fn handler; /**< Must not be NULL.                       */
  uint8_t min_args;      /**< Fewest arguments after the name.        */
  uint8_t max_args;      /**< Most; <= CD_MAX_TOKENS - 1.             */
  const char *help;      /**< Optional, for the caller's own use.     */
} cd_command_t;

/** Dispatcher handle. Fields are readable but must not be written. */
typedef struct {
  const cd_command_t *table;
  size_t count;
  char *line;       /**< Line buffer for cd_feed().           */
  size_t line_size; /**< Bytes, including the terminating NUL. */
  size_t len;       /**< Bytes of the partial line so far.     */
  bool discarding;  /**< Overflowed; skipping to line end.     */
  bool last_cr;     /**< Previous byte was '\r'.               */
  void *ctx;
} cd_t;

typedef enum {
  CD_OK,              /**< The handler ran; see *handler_ret.      */
  CD_PENDING,         /**< cd_feed(): no complete line yet.        */
  CD_EMPTY,           /**< The line had no tokens.                 */
  CD_UNKNOWN,         /**< No row has that name.                   */
  CD_BAD_ARGC,        /**< Argument count outside the row's range. */
  CD_TOO_MANY_TOKENS, /**< More than CD_MAX_TOKENS tokens.         */
  CD_OVERFLOW,        /**< cd_feed(): line too long; discarded.    */
  CD_ERROR            /**< NULL argument or uninitialized.         */
} cd_result_t;

/**
 * @brief Validate the table and bind the line buffer.
 *
 * @param line      Buffer cd_feed() collects bytes into. Required.
 * @param line_size Size of @p line in bytes, including room for the NUL;
 *                  at least 2.
 * @param ctx       Passed to every handler; may be NULL.
 * @return false if @p cd, @p table or @p line is NULL, @p count is 0,
 *         @p line_size < 2, a row has a NULL or empty name, a name containing
 *         a space, tab, '\r' or '\n', a NULL handler, min_args > max_args or
 *         max_args > CD_MAX_TOKENS - 1, or two rows share a name. On failure
 *         *cd is zeroed (unless @p cd is NULL).
 */
bool cd_init(cd_t *cd, const cd_command_t *table, size_t count, char *line,
             size_t line_size, void *ctx);

/**
 * @brief Tokenize @p line in place, look up argv[0], check argc, run handler.
 *
 * @param line        NUL-terminated and writable; may be modified.
 * @param handler_ret Receives the handler's return value on CD_OK; may be
 *                    NULL. Untouched otherwise.
 * @return See cd_result_t. Never CD_PENDING or CD_OVERFLOW.
 */
cd_result_t cd_dispatch(const cd_t *cd, char *line, int *handler_ret);

/**
 * @brief Add one byte to the line buffer; dispatch on a line ending.
 *
 * @param handler_ret As for cd_dispatch().
 * @return CD_PENDING mid-line (and for the '\n' of "\r\n"), CD_OVERFLOW when
 *         an overlong line ends, otherwise the cd_dispatch() result.
 *         CD_ERROR if @p cd is NULL or not initialized.
 */
cd_result_t cd_feed(cd_t *cd, uint8_t byte, int *handler_ret);

/** @brief Drop any partial line, e.g. after a link reset. */
void cd_reset(cd_t *cd);

/** @return The row named @p name, or NULL. For a caller's help command. */
const cd_command_t *cd_find(const cd_t *cd, const char *name);

#ifdef __cplusplus
}
#endif

#endif // TETZONTLI_COMMAND_DISPATCH_H
