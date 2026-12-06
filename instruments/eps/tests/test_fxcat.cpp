// The effect categories (eps_fxcat.h): table, FXCAT.TXT, names as files and the ROM give them.
#include "../pd/engine/eps_fxcat.h"
#include <cstdio>
#include <cstdlib>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    eps::FxCategories C;
    std::string b;
    CHECK(C.category("CHORUS+REVERB", &b) == eps::kFxPreRev && b == "1 CHO>REV 2 REV");
    CHECK(C.category("chorus+revrb ") == eps::kFxPreRev);              // ROM block name, case, spaces
    CHECK(C.category("CMP+DIST+REV") == eps::kFxChain);
    CHECK(C.category("4_CHORUSERS") == eps::kFxParallel);             // as Pd symbols have it
    CHECK(C.category("HALL REVERB") == eps::kFxSingle);
    CHECK(C.category("-THE VODER-") == eps::kFxSpecial);
    CHECK(C.category("MY OWN FX", &b) == eps::kFxOther && b.empty());
    CHECK(eps::fxCategoryParse("Vor+Hall") == eps::kFxPreRev && eps::fxCategoryParse("kette") == eps::kFxChain);
    CHECK(eps::fxCategoryParse("nonsense") == -1);
    const char* path = "/tmp/test_fxcat.txt";
    if (FILE* f = std::fopen(path, "w")) {
        std::fputs("# mine\nMY OWN FX = einzel = 1+2 SPACE\nHALL REVERB = SPECIAL\nBROKEN LINE\nX = nonsense\n", f);
        std::fclose(f);
    }
    CHECK(C.readUser(path) == 2);
    CHECK(C.category("my own fx", &b) == eps::kFxSingle && b == "1+2 SPACE");
    CHECK(C.category("HALL REVERB") == eps::kFxSpecial);               // the file wins
    std::remove(path);
    std::printf("test_fxcat: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
