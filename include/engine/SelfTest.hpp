#pragma once

#include <string>
#include <vector>

namespace pz {

struct SelfTestResult {
    std::string name;
    bool passed = false;
    std::string detail;
};

// Runs every suite, prints one Pass/Fail line per suite, and returns zero only if all pass.
int RunSelfTests();
const std::vector<SelfTestResult>& LastSelfTestResults();

} // namespace pz
