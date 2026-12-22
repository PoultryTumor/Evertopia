#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize localization: reads Configs/language.cfg and loads Languages/<lang>.txt.
 * Safe to call multiple times; base_dir may be NULL or the executable directory. */
void launcher_i18n_init(const char* base_dir);

/* Returns the currently active language name (e.g. "English", "Russian"). */
const char* launcher_i18n_language(void);

/* Switch active language, reload Languages/<lang>.txt, and save Configs/language.cfg.
 * Returns 1 if the language file was loaded, 0 if fallback was used. */
int launcher_i18n_set_language(const char* language);

/* Enumerate selectable languages. */
int launcher_i18n_language_count(void);
const char* launcher_i18n_language_name(int index);
const char* launcher_i18n_language_display_name(int index);

/* Translate an English source string into the active language.
 * Falls back to `english` if no entry is present. */
const char* launcher_i18n_text(const char* english);

#ifdef __cplusplus
}
#endif
