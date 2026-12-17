#include "command_dispatch.h"
#include <string.h>

static bool is_separator(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool is_line_end(uint8_t byte) { return byte == '\r' || byte == '\n'; }

static bool name_is_valid(const char *name) {
  if (name == NULL || name[0] == '\0') {
    return false;
  }
  for (const char *p = name; *p != '\0'; p++) {
    if (is_separator(*p)) {
      return false;
    }
  }
  return true;
}

static bool row_is_valid(const cd_command_t *row) {
  return name_is_valid(row->name) && row->handler != NULL &&
         row->max_args < CD_MAX_TOKENS && row->min_args <= row->max_args;
}

static bool tokenizer(char *line, char *argv[], int *argc) {
  char *p = line;
  *argc = 0;
  for (;;) {
    while (is_separator(*p)) {
      p++;
    }
    if (*p == '\0')
      break;
    if (*argc == CD_MAX_TOKENS)
      return false;

    argv[(*argc)++] = p;

    // Walk to the end of this token.
    while (*p != '\0' && !is_separator(*p)) {
      p++;
    }

    // Cut the token off: overwrite its separator with '\0' and step past it.
    // If we stopped on the line's own '\0', leave it; the next pass breaks.
    if (*p != '\0') {
      *p = '\0';
      p++;
    }
  }

  argv[*argc] = NULL;
  return true;
}

bool cd_init(cd_t *cd, const cd_command_t *table, size_t count, char *line,
             size_t line_size, void *ctx) {
  if (cd == NULL) {
    return false;
  }

  *cd = (cd_t){0};

  if (table == NULL || line == NULL || count == 0u || line_size < 2u) {
    return false;
  }

  for (size_t i = 0u; i < count; i++) {
    if (!row_is_valid(&table[i])) {
      return false;
    }
  }

  for (size_t i = 0u; i < count; i++) {
    for (size_t j = i + 1u; j < count; j++) {
      if (strcmp(table[i].name, table[j].name) == 0) {
        return false;
      }
    }
  }

  cd->table = table;
  cd->count = count;
  cd->line = line;
  cd->line_size = line_size;
  cd->ctx = ctx;

  return true;
}

const cd_command_t *cd_find(const cd_t *cd, const char *name) {
  if (cd == NULL || cd->table == NULL || name == NULL) {
    return NULL;
  }

  for (size_t i = 0u; i < cd->count; i++) {
    if (strcmp(cd->table[i].name, name) == 0) {
      return &cd->table[i];
    }
  }

  return NULL;
}

cd_result_t cd_dispatch(const cd_t *cd, char *line, int *handler_ret) {
  if (cd == NULL || cd->table == NULL || line == NULL) {
    return CD_ERROR;
  }

  char *argv[CD_MAX_TOKENS + 1];
  int argc;

  if (!tokenizer(line, argv, &argc)) {
    return CD_TOO_MANY_TOKENS;
  }

  if (argc == 0) {
    return CD_EMPTY;
  }

  const cd_command_t *cmd = cd_find(cd, argv[0]);
  if (cmd == NULL) {
    return CD_UNKNOWN;
  }

  int args = argc - 1; // argv[0] is the command name, not an argument
  if (args < cmd->min_args || args > cmd->max_args) {
    return CD_BAD_ARGC;
  }

  int ret = cmd->handler(argc, argv, cd->ctx);
  if (handler_ret != NULL) {
    *handler_ret = ret;
  }

  return CD_OK;
}

void cd_reset(cd_t *cd) {
  if (cd == NULL) {
    return;
  }

  cd->len = 0;
  cd->discarding = false;
  cd->last_cr = false;
}

cd_result_t cd_feed(cd_t *cd, uint8_t byte, int *handler_ret) {
  if (cd == NULL || cd->table == NULL || cd->line == NULL) {
    return CD_ERROR;
  }

  // '\0' bytes are invisible: dropped before last_cr is looked at, so
  // "\r\0\n" is still one line ending.
  if (byte == '\0') {
    return CD_PENDING;
  }

  // The '\n' of "\r\n": the line already ended at the '\r'.
  if (byte == '\n' && cd->last_cr) {
    cd->last_cr = false;
    return CD_PENDING;
  }
  cd->last_cr = (byte == '\r');

  if (is_line_end(byte)) {
    if (cd->discarding) {
      cd->discarding = false;
      cd->len = 0u;
      return CD_OVERFLOW;
    }

    cd->line[cd->len] = '\0';
    cd->len = 0u; // ready for the next line before the handler runs
    return cd_dispatch(cd, cd->line, handler_ret);
  }

  if (cd->discarding) {
    return CD_PENDING;
  }

  // Keep one byte for the NUL. A line that does not fit is never run
  // truncated: drop what we have and skip to its line ending.
  if (cd->len == cd->line_size - 1u) {
    cd->discarding = true;
    cd->len = 0u;
    return CD_PENDING;
  }

  cd->line[cd->len++] = (char)byte;
  return CD_PENDING;
}
