// Which RetroArch .cht a game gets (cheats.cpp's find_cht, BananaLinux #301): an Undub or untagged ROM got the USA's
// file even for a Japanese game. A folder of empty .cht files; the game's name and its header's region letter.
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "cheats.h"

using namespace bananads;

static int fails = 0;
static void expect(const char* what, const std::string& got, const std::string& want) {
    if (got == want) return;
    fprintf(stderr, "FAIL %s: got \"%s\", want \"%s\"\n", what, got.c_str(), want.c_str());
    fails++;
}

static void touch(const std::string& path) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) {
        perror(path.c_str());
        exit(2);
    }
    fclose(f);
}

int main() {
    char tmpl[] = "/tmp/bananads-cheats-XXXXXX";
    if (!mkdtemp(tmpl)) {
        perror("mkdtemp");
        return 2;
    }
    const std::string d = tmpl;
    for (const char* n : {"Game (USA)", "Game (Europe)", "Game (Japan)", "Other Game (USA)"}) touch(d + "/" + n + ".cht");
    const std::string usa = d + "/Game (USA).cht", eur = d + "/Game (Europe).cht", jpn = d + "/Game (Japan).cht";

    // a region in the name (BananaOS's patch 0012): that region's file, whatever the header says
    expect("Game (Europe)", find_cht("Game (Europe)", d, 0), eur);
    expect("Game (Europe), header E", find_cht("Game (Europe)", d, 'E'), eur);
    expect("Game (Europe) (Rev 1)", find_cht("Game (Europe) (Rev 1)", d, 0), eur);
    expect("Game (Japan) (Undub), header E", find_cht("Game (Japan) (Undub)", d, 'E'), jpn);
    expect("Game (Korea): no Korean file", find_cht("Game (Korea)", d, 0), "");
    // no region in the name: the header's game code's last letter picks it first; without a file of its region, the
    // order of before (the USA's, then Europe's): such a game keeps the cheats it had
    expect("Game (Undub), header J", find_cht("Game (Undub)", d, 'J'), jpn);
    expect("Game (Undub), header E", find_cht("Game (Undub)", d, 'E'), usa);
    expect("Game, header P", find_cht("Game", d, 'P'), eur);
    expect("Game, header K: no Korean file", find_cht("Game", d, 'K'), usa);
    expect("Other Game, header J: no Japanese file", find_cht("Other Game", d, 'J'), d + "/Other Game (USA).cht");
    // no region known (no header, a letter of no region, homebrew's '#'): the USA's, then Europe's, as before
    expect("Game (Undub), no header", find_cht("Game (Undub)", d, 0), usa);
    expect("Game (Undub), header X", find_cht("Game (Undub)", d, 'X'), usa);
    expect("Game (Undub), header #", find_cht("Game (Undub)", d, '#'), usa);
    // the game's own name always wins
    touch(d + "/Game (Undub).cht");
    expect("exact name, header J", find_cht("Game (Undub)", d, 'J'), d + "/Game (Undub).cht");
    expect("exact name, no header", find_cht("Game (Undub)", d, 0), d + "/Game (Undub).cht");

    // Cheats::load passes the letter on, and source() names the file the list came from
    Cheats c;
    c.load("Game (Trainer)", d + "/no-mch-here", {d + "/missing", d}, 'J');
    expect("Cheats::load, header J", c.source(), jpn);
    c.load("Game (Trainer)", d + "/no-mch-here", {d + "/missing", d});
    expect("Cheats::load, no header", c.source(), usa);

    for (const char* n : {"Game (USA)", "Game (Europe)", "Game (Japan)", "Other Game (USA)", "Game (Undub)"})
        unlink((d + "/" + n + ".cht").c_str());
    rmdir(d.c_str());
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
