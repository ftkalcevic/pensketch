// The user guide (docs/help.html) must describe every ribbon button and every
// button on the floating bars: a new button without help fails this test.
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

#include "testing.h"

namespace {

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The text of a C++ function's body, from its signature to the next line
// that starts with "}" (good enough for main_window.cpp's style).
std::string functionBody(const std::string& src, const std::string& signature) {
    const auto start = src.find(signature);
    if (start == std::string::npos) return {};
    const auto end = src.find("\n}", start);
    return src.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// Labels of buttons written as {kCmdSomething, "Label", glyph(...)}.
std::set<std::string> buttonLabels(const std::string& code) {
    std::set<std::string> out;
    static const std::regex re(R"re(\{kCmd\w+(?:\s*\+\s*[^,]+)?,\s*"([^"]+)",\s*glyph\()re");
    for (auto it = std::sregex_iterator(code.begin(), code.end(), re); it != std::sregex_iterator(); ++it)
        out.insert((*it)[1].str());
    return out;
}

const std::string kSource = PENSKETCH_SOURCE_DIR;

}  // namespace

TEST(Help, EveryRibbonButtonIsInTheGuide) {
    const std::string src = readFile(kSource + "/windows/src/main_window.cpp");
    const std::string help = readFile(kSource + "/docs/help.html");
    CHECK(!src.empty());
    CHECK(!help.empty());
    const auto labels = buttonLabels(functionBody(src, "std::vector<RibbonGroup> buildRibbonGroups("));
    CHECK(labels.size() >= 25);  // sanity: the parse found the ribbon
    for (const auto& l : labels) {
        const bool found = help.find("data-button=\"" + l + "\"") != std::string::npos;
        if (!found) std::cerr << "  docs/help.html has no data-button=\"" << l << "\"\n";
        CHECK(found);
    }
}

TEST(Help, EveryFloatingBarButtonIsInTheGuide) {
    const std::string src = readFile(kSource + "/windows/src/main_window.cpp");
    const std::string help = readFile(kSource + "/docs/help.html");
    const auto labels = buttonLabels(functionBody(src, "void MainWindow::layoutActionBar()"));
    CHECK(labels.size() >= 10);
    for (const auto& l : labels) {
        const bool found = help.find("data-bar=\"" + l + "\"") != std::string::npos;
        if (!found) std::cerr << "  docs/help.html has no data-bar=\"" << l << "\"\n";
        CHECK(found);
    }
}

TEST(Help, GuideImagesExist) {
    const std::string help = readFile(kSource + "/docs/help.html");
    static const std::regex re(R"re(src="(images/[^"]+)")re");
    int n = 0;
    for (auto it = std::sregex_iterator(help.begin(), help.end(), re); it != std::sregex_iterator(); ++it) {
        ++n;
        std::ifstream f(kSource + "/docs/" + (*it)[1].str(), std::ios::binary);
        if (!f) std::cerr << "  missing " << (*it)[1].str() << "\n";
        CHECK(static_cast<bool>(f));
    }
    CHECK(n >= 3);
}

TEST(Help, EveryRibbonButtonHasATooltip) {
    // Every ribbon button is written {kCmd..., "Label", glyph(...), "tip", "key", "why greyed out"}
    // with a tip that says what it does.
    const std::string src = readFile(kSource + "/windows/src/main_window.cpp");
    const std::string body = functionBody(src, "std::vector<RibbonGroup> buildRibbonGroups(");
    static const std::regex any(R"re(\{kCmd\w+,\s*"([^"]+)",\s*glyph\(0x[0-9A-Fa-f]+\)([^}]*)\})re");
    static const std::regex tipped(R"re(^,\s*"([^"]+)",\s*"([^"]*)",\s*"([^"]*)"\s*$)re");
    int n = 0;
    for (auto it = std::sregex_iterator(body.begin(), body.end(), any); it != std::sregex_iterator(); ++it) {
        ++n;
        const std::string rest = (*it)[2].str();
        const bool ok = std::regex_match(rest, tipped);
        if (!ok) std::cerr << "  no tooltip for ribbon button \"" << (*it)[1].str() << "\"" << std::endl;
        CHECK(ok);
    }
    CHECK(n >= 50);
}
