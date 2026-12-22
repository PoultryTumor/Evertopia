#include "launcher_i18n.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

#if defined(_WIN32)
#include <direct.h>
#define I18N_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define I18N_MKDIR(p) mkdir((p), 0755)
#endif

namespace {

struct LangDef {
    const char* name;
    const char* display_name;
    const char* short_code;
};

static const LangDef kLanguages[] = {
    {"English", "English", "en"},
    {"Russian", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (Russian)", "ru"},
    {"Spanish", "Espa\xC3\xB1ol (Spanish)", "es"},
    {"German", "Deutsch (German)", "de"},
    {"French", "Fran\xC3\xA7" "ais (French)", "fr"},
    {"Portuguese", "Portugu\xC3\xAAs (Portuguese)", "pt"},
    {"Italian", "Italiano (Italian)", "it"},
    {"Polish", "Polski (Polish)", "pl"},
};

static const int kLanguageCount = (int)(sizeof(kLanguages) / sizeof(kLanguages[0]));

static bool g_initialized = false;
static std::string g_base_dir;
static std::string g_current_lang = "English";
static std::unordered_map<std::string, std::string> g_strings;

static std::string join_path(const std::string& base, const std::string& rel) {
    if (base.empty()) return rel;
    char last = base.back();
    if (last == '/' || last == '\\') return base + rel;
    return base + "/" + rel;
}

static std::string normalize_language_name(const char* raw) {
    if (!raw || !raw[0]) return "English";
    std::string s(raw);
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t'))
        ++start;
    if (start > 0) s.erase(0, start);

    for (int i = 0; i < kLanguageCount; ++i) {
        if (s == kLanguages[i].name || s == kLanguages[i].short_code)
            return kLanguages[i].name;
    }
    // Case-insensitive match
    std::string lower = s;
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    }
    if (lower == "en" || lower == "en-us" || lower == "english") return "English";
    if (lower == "ru" || lower == "ru-ru" || lower == "russian") return "Russian";
    if (lower == "es" || lower == "es-es" || lower == "es-419" || lower == "spanish" || lower == "espanol") return "Spanish";
    if (lower == "de" || lower == "de-de" || lower == "de-at" || lower == "de-ch" || lower == "german" || lower == "deutsch") return "German";
    if (lower == "fr" || lower == "fr-fr" || lower == "fr-ca" || lower == "french" || lower == "francais") return "French";
    if (lower == "pt" || lower == "pt-br" || lower == "pt-pt" || lower == "portuguese" || lower == "portugues") return "Portuguese";
    if (lower == "it" || lower == "it-it" || lower == "italian" || lower == "italiano") return "Italian";
    if (lower == "pl" || lower == "pl-pl" || lower == "polish" || lower == "polski") return "Polish";
    return "English";
}

static std::string unescape_str(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '\\' && i + 1 < in.size()) {
            char next = in[i + 1];
            if (next == 'n') { out.push_back('\n'); ++i; continue; }
            if (next == 'r') { out.push_back('\r'); ++i; continue; }
            if (next == 't') { out.push_back('\t'); ++i; continue; }
            if (next == '\\') { out.push_back('\\'); ++i; continue; }
            if (next == '=') { out.push_back('='); ++i; continue; }
        }
        out.push_back(in[i]);
    }
    return out;
}

static FILE* open_read_with_fallback(const std::string& rel) {
    if (FILE* f = std::fopen(rel.c_str(), "rb")) return f;
    if (!g_base_dir.empty()) {
        std::string full = join_path(g_base_dir, rel);
        if (FILE* f = std::fopen(full.c_str(), "rb")) return f;
    }
    return nullptr;
}

static bool load_language_file(const std::string& lang_name) {
    g_strings.clear();
    std::string rel = "Languages/" + lang_name + ".txt";
    FILE* f = open_read_with_fallback(rel);
    if (!f) return false;

    std::string content;
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        content.append(buf, n);
    }
    std::fclose(f);

    // Strip UTF-8 BOM if present
    size_t pos = 0;
    if (content.size() >= 3 &&
        (unsigned char)content[0] == 0xEF &&
        (unsigned char)content[1] == 0xBB &&
        (unsigned char)content[2] == 0xBF) {
        pos = 3;
    }

    while (pos < content.size()) {
        size_t nl = content.find('\n', pos);
        if (nl == std::string::npos) nl = content.size();
        std::string line = content.substr(pos, nl - pos);
        pos = (nl < content.size()) ? nl + 1 : content.size();

        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        // Find first unescaped '='
        size_t eq = std::string::npos;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '\\' && i + 1 < line.size()) {
                ++i;
                continue;
            }
            if (line[i] == '=') {
                eq = i;
                break;
            }
        }
        if (eq == std::string::npos || eq == 0) continue;

        std::string key = unescape_str(line.substr(0, eq));
        std::string val = unescape_str(line.substr(eq + 1));
        if (!key.empty()) {
            g_strings[key] = val;
        }
    }
    return true;
}

static std::string read_saved_language() {
    FILE* f = open_read_with_fallback("Configs/language.cfg");
    if (!f) return "English";
    char line[256];
    std::string result = "English";
    while (std::fgets(line, sizeof(line), f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == '#' || *p == '\0' || *p == '\r' || *p == '\n') continue;
        if (std::strncmp(p, "Language", 8) == 0) {
            char* eq = std::strchr(p + 8, '=');
            if (eq) {
                result = normalize_language_name(eq + 1);
                break;
            }
        }
    }
    std::fclose(f);
    return result;
}

static void save_language_cfg(const std::string& lang_name) {
    I18N_MKDIR("Configs");
    FILE* f = std::fopen("Configs/language.cfg", "wb");
    if (!f && !g_base_dir.empty()) {
        std::string dir = join_path(g_base_dir, "Configs");
        I18N_MKDIR(dir.c_str());
        std::string full = join_path(g_base_dir, "Configs/language.cfg");
        f = std::fopen(full.c_str(), "wb");
    }
    if (f) {
        std::fprintf(f, "Language = %s\n", lang_name.c_str());
        std::fclose(f);
    }
}

} // namespace

extern "C" {

void launcher_i18n_init(const char* base_dir) {
    if (base_dir && base_dir[0]) {
        g_base_dir = base_dir;
    }
    if (!g_initialized) {
        g_initialized = true;
        g_current_lang = read_saved_language();
        load_language_file(g_current_lang);
    } else if (g_strings.empty() && base_dir && base_dir[0]) {
        // Retry loading if base_dir was supplied after an earlier auto-init
        g_current_lang = read_saved_language();
        load_language_file(g_current_lang);
    }
}

const char* launcher_i18n_language(void) {
    if (!g_initialized) launcher_i18n_init(nullptr);
    return g_current_lang.c_str();
}

int launcher_i18n_set_language(const char* language) {
    if (!g_initialized) launcher_i18n_init(nullptr);
    std::string norm = normalize_language_name(language);
    g_current_lang = norm;
    bool ok = load_language_file(g_current_lang);
    save_language_cfg(g_current_lang);
    return ok ? 1 : 0;
}

int launcher_i18n_language_count(void) {
    return kLanguageCount;
}

const char* launcher_i18n_language_name(int index) {
    if (index < 0 || index >= kLanguageCount) return "English";
    return kLanguages[index].name;
}

const char* launcher_i18n_language_display_name(int index) {
    if (index < 0 || index >= kLanguageCount) return "English";
    return kLanguages[index].display_name;
}

const char* launcher_i18n_text(const char* english) {
    if (!english) return "";
    if (!g_initialized) launcher_i18n_init(nullptr);
    auto it = g_strings.find(english);
    if (it != g_strings.end()) {
        return it->second.c_str();
    }
    return english;
}

} // extern "C"
