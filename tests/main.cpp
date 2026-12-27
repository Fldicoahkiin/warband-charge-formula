#include "check.h"

int main() {
    for (const Test& test : tests()) {
        int before = failures;
        test.run();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", test.name);
    }
    std::printf("%zu tests, %d failures\n", tests().size(), failures);
    return failures ? 1 : 0;
}
