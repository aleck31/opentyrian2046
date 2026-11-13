#ifndef I18N_H
#define I18N_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern bool i18n_chinese;
extern bool i18n_story_screen;
extern const char *i18n_directory;

// Original reads and record ordinals stay independent of the selected language.
void i18n_read_story(char *text, size_t size, FILE *file, unsigned *record);
const char *i18n_story(unsigned episode, unsigned record, const char *context, const char *english);
const char *i18n_cube(unsigned episode, unsigned cube, const char *field, unsigned line, const char *english);
FILE *i18n_open_asset(const char *name);
void i18n_shutdown(void);
bool i18n_utf8_next(const char **text, uint32_t *codepoint);

#endif
