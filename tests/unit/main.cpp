// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Test runner for the native unit tests. Each test file exposes a
// `int test_<name>()` returning 0 on success; this runner calls them all.
#include <cstdio>
#include <cstring>

int test_feedback();
int test_fixed();
int test_shadows();
int test_result_scene();
int test_blood();
int test_settings();
int test_constants();
int test_physics();
int test_logic();
int test_match();
int test_rules();
int test_cpu();
int test_reference();

struct TestCase {
    const char* name;
    int (*fn)();
};

constexpr TestCase kTests[] = {
    {"fixed", test_fixed},
    {"shadows", test_shadows},
    {"result-scene", test_result_scene},
    {"blood", test_blood},
    {"settings", test_settings},
    {"constants", test_constants},
    {"physics", test_physics},
    {"logic", test_logic},
    {"rules", test_rules},
    {"match", test_match},
    {"feedback",test_feedback},
    {"cpu", test_cpu},
    {"reference-crosscheck", test_reference},
};

int main() {
    // Line-buffered even into a pipe, so a hanging test shows how far it got.
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    int failures = 0;
    for (const TestCase& t : kTests) {
        std::printf("[ RUN  ] %s\n", t.name);
        std::fflush(stdout);
        int rc = t.fn();
        if (rc == 0) {
            std::printf("[  OK  ] %s\n", t.name);
        } else {
            std::printf("[ FAIL ] %s (code %d)\n", t.name, rc);
            ++failures;
        }
    }
    if (failures == 0) {
        std::puts("ALL UNIT TESTS PASSED");
        return 0;
    }
    std::printf("%d TEST(S) FAILED\n", failures);
    return 1;
}
