#include "../FontPick.h"
#include <cstdio>

using namespace FontPick;
static int g_total = 0, g_fail = 0;
#define CHECK(c) do { ++g_total; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    CHECK(normalize("Cascadia Mono") == "cascadiamono");
    CHECK(normalize("  JetBrains-Mono_NL ") == "jetbrainsmononl");
    CHECK(normalize("") == "");
    CHECK(normalize("\xe6\x96\x87\xe6\xb3\x89") == "\xe6\x96\x87\xe6\xb3\x89");          // non-Latin names are kept
    CHECK(primary_family("DejaVu Sans,DejaVu Sans Condensed") == "DejaVu Sans");
    CHECK(primary_family("Fira Code") == "Fira Code");

    const std::vector<std::string> inst = {"sans", "Liberation Mono", "DejaVu Sans,DejaVu Sans Light", "Fira Code", "Consolas"};
    CHECK(find_family(inst, "fira code") == 3);
    CHECK(find_family(inst, "FIRACODE") == 3);
    CHECK(find_family(inst, "DejaVu Sans") == 2);                   // primary part of a list
    CHECK(find_family(inst, "DejaVu Sans Light") == -1);            // only whole name or primary part
    CHECK(find_family(inst, "Menlo") == -1);
    CHECK(find_family(inst, "") == -1);
    CHECK(find_family(inst, "  ") == -1);
    CHECK(find_family(std::vector<std::string>(), "x") == -1);

    std::string picked;
    CHECK(pick_first(inst, {"Cascadia Mono", "consolas", "Fira Code"}, &picked) == 4 && picked == "Consolas");   // order of the preferences wins
    CHECK(pick_first(inst, {"Menlo", "Monaco"}, &picked) == -1);
    CHECK(pick_first(inst, std::vector<std::string>(), &picked) == -1);
    CHECK(pick_first(inst, {"liberation mono"}, nullptr) == 1);

    CHECK(is_monospace({10, 10, 10, 10}));
    CHECK(!is_monospace({10, 10, 11, 10}));
    CHECK(!is_monospace({0, 0, 0, 0}));
    CHECK(!is_monospace({10}));
    CHECK(!is_monospace(std::vector<int>()));

    CHECK(is_auto("") && is_auto("auto") && is_auto("Auto") && is_auto("Courier") && is_auto("COURIER"));
    CHECK(!is_auto("Courier New") && !is_auto("DejaVu Sans Mono"));

#if defined(_WIN32)
    CHECK(!default_mono().empty() && !default_ui().empty());
#elif defined(__APPLE__)
    CHECK(!default_mono().empty() && !default_ui().empty());
#else
    CHECK(default_mono().empty() && default_ui().empty());           // Linux keeps the system's own fonts
#endif
    std::printf("%d/%d font checks passed\n", g_total - g_fail, g_total);
    return g_fail ? 1 : 0;
}
