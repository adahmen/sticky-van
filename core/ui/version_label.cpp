#include "version_label.h"

#include <cstring>

namespace {

// Liest mindestens ein Zeichen aus set und rückt at weiter.
bool run(const std::string &text, size_t &at, const char *set)
{
    const size_t start = at;
    while (at < text.size() && text[at] != 0 && std::strchr(set, text[at]) != nullptr) ++at;
    return at > start;
}

bool literal(const std::string &text, size_t &at, const char *word)
{
    const size_t length = std::strlen(word);
    if (text.compare(at, length, word) != 0) return false;
    at += length;
    return true;
}

}  // namespace

std::string version_label(const std::string &version)
{
    const std::string name = "sticky-van ";
    const std::string own = name + "Eigenbau";
    const char *digits = "0123456789";
    size_t at = 0;
    if (!literal(version, at, "v") || !run(version, at, digits) || !literal(version, at, ".") ||
        !run(version, at, digits) || !literal(version, at, ".") || !run(version, at, digits)) {
        return own;
    }
    const size_t release = at;
    // Anhang von git describe: "-<Anzahl>-g<Kennung>" und/oder "-dirty".
    size_t commits = at;
    if (literal(version, commits, "-") && run(version, commits, digits) && literal(version, commits, "-g") &&
        run(version, commits, "0123456789abcdef")) {
        at = commits;
    }
    literal(version, at, "-dirty");
    if (at != version.size()) return own;
    return name + version.substr(0, release) + (release < version.size() ? "+" : "");
}
