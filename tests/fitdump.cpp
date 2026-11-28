// Developer tool: runs Clean up (and optionally accepts the suggestions) on
// every stroke of a saved sketch, prints what each stroke became, and saves
// the result. Usage: pensketch_fitdump in.json out.json [accept]
#include <chrono>
#include <cstdio>
#include <string>

#include "pensketch/ink_controller.h"
#include "pensketch/sketch_io.h"

using namespace pensketch;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: pensketch_fitdump in.json out.json [accept]\n");
        return 2;
    }
    Document doc = loadFromFile(argv[1]);
    UndoStack undo;
    InkController ink(doc, undo);
    // Start from ink only: clear any geometry saved with the sketch.
    std::vector<Primitive> none;
    std::vector<Constraint> noCons;
    undo.execute(std::make_unique<GeometryCommand>("reset", doc.geometry(), doc.constraints(), none, noCons), doc);
    ink.selectAll();
    ink.cleanUp();
    std::printf("suggestions %zu\n", ink.suggestions().size());
    const auto t0 = std::chrono::steady_clock::now();
    const auto& preview = ink.preview();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("preview: %zu primitives, converged %d, %.1f ms\n", preview.geometry.size(),
                preview.solve.converged ? 1 : 0, ms);
    if (argc > 3 && std::string(argv[3]) == "accept") {
        ink.acceptSuggestions();
        std::printf("solve converged %d maxError %.4f\n", ink.lastSolve().converged ? 1 : 0, ink.lastSolve().maxError);
    }
    for (const auto& s : doc.strokes()) {
        std::string k;
        for (const auto& p : doc.geometry())
            if (p.source == s.id) k += p.kind == PrimitiveKind::Line ? 'L' : p.kind == PrimitiveKind::Arc ? 'A' : 'C';
        std::printf("stroke %3d: %s\n", static_cast<int>(s.id), k.c_str());
    }
    saveToFile(doc, argv[2]);
    return 0;
}
