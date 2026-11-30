// The app window: wires Win32 messages to the core (Design, InkController,
// UndoStack, SceneRenderer, picking) and draws through D2DCanvas. Keep logic
// out of here; if it can be written without Windows, it belongs in core/.
//
// The main view is one 3D workspace. Every sketch lives on a plane; in
// sketch mode the camera looks straight at that plane and the 2D tools work
// on it as they did on the page. Each sketch has its own InkController and
// undo history; ink() is the one taking the pen now (the sketch being
// edited, or outside sketch mode the free ink on the screen plane).
#pragma once

#include <windows.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "d2d_canvas.h"
#include "d3d_scene.h"
#include "display_metrics.h"
#include "text_input.h"
#include "pensketch/action_bar.h"
#include "pensketch/camera3d.h"
#include "pensketch/design.h"
#include "pensketch/design_history.h"
#include "pensketch/kernel.h"
#include "pensketch/regenerate.h"
#include "pensketch/document.h"
#include "pensketch/ink_controller.h"
#include "pensketch/model_tree.h"
#include "pensketch/pen_stats.h"
#include "pensketch/picking.h"
#include "pensketch/ribbon.h"
#include "pensketch/scene_renderer.h"
#include "pensketch/touch_gesture.h"
#include "pensketch/touch_sizes.h"
#include "pensketch/undo.h"
#include "pensketch/view_transform.h"
#include "pointer_input.h"

namespace pensketch::win {

// "No pointer pressed": pointer ids can be 0, so 0 cannot mean none.
constexpr UINT32 kNoPointer = 0xFFFFFFFFu;

class MainWindow {
public:
    MainWindow();
    bool create(HINSTANCE inst, int show);
    HWND hwnd() const { return hwnd_; }
    HACCEL accelerators() const { return accel_; }
    bool isEditingText() const { return textEdit_ != nullptr; }

    // Opens a file given on the command line.
    void openOnStartup(const std::filesystem::path& path);

private:
    static LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    void onCommand(int id);
    void onPaint();
    void onMouseWheel(WPARAM wp, LPARAM lp, bool horizontal);
    void deliver(const std::vector<PenEvent>& events);
    void afterChange();
    void updateTitle();
    void updateMenu();
    std::wstring readoutText();
    std::wstring screenText() const;  // the readout's screen size line(s)
    void screenSizeDialog();          // Options > Screen size...
    void applyDpiSizes();
    void syncInkScale();
    void setDisplay(DisplayMode m);

    // Ribbon (the large-button strip at the top, for pen and finger)
    void layoutRibbon();
    double ribbonScale() const;  // DPI scale, raised so buttons are at least 9 mm on the glass
    RibbonButtonState commandState(int id) const;  // also drives the menu ticks and greying
    Vec2 clientPoint(LPARAM screenLp) const;
    bool ribbonPointer(UINT msg, WPARAM wp, LPARAM lp);  // true = the ribbon took the message
    bool ribbonMouse(UINT msg, WPARAM wp, LPARAM lp);
    // The floating bar beside a selected piece (Line/Arc, Merge, ...).
    void layoutActionBar();
    // Text: the box for typing (and the touch keyboard), and the handwriting test.
    void openTextEdit(const InkController::TextEditRequest& r);
    void closeTextEdit(bool commit);
    static LRESULT CALLBACK textEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
    void handwritingTest();
    void openHelp();  // the user guide in the default browser
    // The Text controls (ribbon and bar): font, size, bigger/smaller, bold, italic.
    void changeTextStyle(const TextStyleChange& c);
    void pickFont();
    void pickTextSize();
    void updateTextControls();  // the ribbon's Font and Size buttons show the current style
    void styleTextEdit();       // the text box in the style of what it edits
    void enterDimension(const InkController::DimensionRequest& r);
    void chooseConstraint(const InkController::ConstrainRequest& r);  // the list, then add it  // the number pad, then set it
    bool barPointer(UINT msg, WPARAM wp, LPARAM lp);
    bool barMouse(UINT msg, LPARAM lp);
    // Fingers pan (one) and zoom (two) when they don't draw, and tap
    // suggestion labels whether or not they draw.
    bool touchGesture(UINT msg, WPARAM wp, LPARAM lp);
    void zoomBy(double factor);

    // Files
    bool confirmDiscard();  // true = ok to throw away current changes
    void fileNew();
    void fileOpen();
    bool fileSave(bool askName);
    void loadFile(const std::filesystem::path& path);
    void showError(const std::wstring& what, const std::exception& e);

    HWND hwnd_ = nullptr;
    HMENU menu_ = nullptr;
    void toggleFullScreen();
    void fitFullScreen();
    bool fullScreen_ = false;
    WINDOWPLACEMENT savedPlacement_{};
    LONG_PTR savedStyle_ = 0;
    HACCEL accel_ = nullptr;

    SceneRenderer renderer_;
    ViewTransform view_;   // sketch mm to screen for the sketch taking the pen (from the camera)
    PenStats stats_;
    D2DCanvas canvas_;
    std::unique_ptr<PointerInput> input_;

    std::filesystem::path filePath_;
    bool showReadout_ = true;
    std::wstring status_;  // last clean up / accept result, shown in the readout

    // Panning with the right or middle mouse button.
    bool panning_ = false;
    POINT panLast_{};

    struct NavPointer {
        Vec2 last;
        Vec2 down;
        double downMs = 0;
        bool pen = false;
        bool barrel = false;
        bool moved = false;
    };
    std::map<UINT32, NavPointer> nav_;  // pointers turning, moving or zooming the view
    bool mouseOrbit_ = false;           // left button dragging the view (outside sketch mode)
    POINT mouseLast_{};
    POINT mouseDown_{};
    bool mouseMoved_ = false;
    bool navPointer(UINT msg, WPARAM wp, LPARAM lp);  // fingers outside sketch mode
    void fit3d();
    void sync3dViewport();
    void addTestSolid();
    void setRibbonMode();  // the 2D sketch groups only in sketch mode

    // ---- The design and the sketches' ink controllers ----
    Design design_;
    struct SketchSession {
        Document* doc = nullptr;
        Document own;  // the scratch session's document (no sketch)
        UndoStack undo;
        std::unique_ptr<InkController> ink;
    };
    std::map<SketchId, std::unique_ptr<SketchSession>> sessions_;
    std::unique_ptr<SketchSession> scratch_;  // takes the pen when no sketch does
    SketchId inkSketch_ = 0;                  // whose controller ink() is (0: scratch)
    SketchId freeInk_ = 0;                    // the free ink sketch outside sketch mode
    bool sketchMode_ = false;
    DesignHistory history_;                   // features and the design's own solids
    bool designUndoLast_ = false;             // outside sketch mode, Undo goes there first
    bool designDirty_ = false;                // planes or sketches added since the last save
    SketchSession& sessionFor(SketchId id);
    SketchSession& current() const;
    InkController& ink() const { return *current().ink; }
    Document& doc() const { return *current().doc; }
    UndoStack& undo() const { return current().undo; }
    Camera3D& cam() { return design_.camera; }
    const Camera3D& cam() const { return design_.camera; }
    void activateInk(SketchId id);       // copies the user's settings across
    const Plane& inkPlane() const;       // the plane ink() draws on
    Plane inputPlane_;                   // what pen points are cast onto now
    Plane scratchPlane_;                 // the screen plane, when no sketch takes the pen
    Vec2 toSketch(Vec2 screenPx) const;  // ray cast onto inputPlane_
    void syncView();                     // view_ from the camera and the ink plane
    bool dirty() const;
    void markClean();
    void resetDesign(Design d);          // New / Open

    // ---- Sketch mode ----
    void enterSketch(SketchId id);
    void sketchOnSelection();            // the ribbon's Sketch button
    void finishSketch();
    SketchId freeInkForView(bool create);  // the free ink sketch on the screen plane
    void clampSketchZoom();

    // ---- The camera ----
    bool animating_ = false;
    Camera3D animFrom_, animTo_;
    double animStartMs_ = 0;
    static constexpr double kAnimMs = 380.0;
    void animateTo(const Camera3D& to);
    void stepAnimation();
    Camera3D savedCamera_;  // the view before sketch mode
    void panView(Vec2 deltaPx);
    void zoomView(Vec2 atPx, double factor);
    struct CacheKey {
        std::uint64_t content = ~0ull;
        Vec3 target;
        double yaw = 0, pitch = 0, scale = 0;
        bool perspective = false, sketchMode = false;
        Vec2 centre;
        SketchId ink = 0;
        bool operator==(const CacheKey& o) const {
            return content == o.content && target == o.target && yaw == o.yaw && pitch == o.pitch && scale == o.scale &&
                   perspective == o.perspective && sketchMode == o.sketchMode && centre == o.centre && ink == o.ink;
        }
    };
    CacheKey cacheKey_;

    // ---- Picking and the model tree ----
    Pick hover_, selected_;
    ModelTree tree_;
    UINT32 treePointerId_ = kNoPointer;  // pen or finger pressed on the tree
    bool treeMouseDown_ = false;
    int treePressed_ = ModelTree::kNone;
    void layoutTree();
    bool treePointer(UINT msg, WPARAM wp, LPARAM lp);
    bool treeMouse(UINT msg, WPARAM wp, LPARAM lp);
    void treeTap(int row, double nowMs);
    Pick pickUnder(Vec2 screenPx) const;
    void setHover(const Pick& p);
    void selectPick(const Pick& p, Vec2 at, double nowMs);  // a tap: select, or edit a sketch on a double tap
    double lastTapMs_ = -1e9;
    Pick lastTap_;
    Vec2 lastTapAt_;
    // Drawing the workspace
    void drawScene(Canvas& c);        // planes, solids, sketches (into the cache)
    void drawPlanes(Canvas& c);
    void drawPlaneGrid(Canvas& c);
    void drawHighlights(Canvas& c);
    void drawLive(Canvas& c);         // the stroke being drawn, handles, suggestions...

    // ---- The pen outside sketch mode: a tap picks, a stroke is free ink ----
    struct PendingPen {
        UINT32 id = kNoPointer;
        Vec2 downPx;
        double downMs = 0;
        bool drawing = false;
        std::vector<PenEvent> events;
    };
    PendingPen pending_;
    bool workspacePen(UINT msg, WPARAM wp, LPARAM lp);  // true = handled
    void deliverTo(const std::vector<PenEvent>& events);

    std::string kernelName_;  // the geometry kernel this build has (About)

    // ---- 3D features and the part ----
    std::unique_ptr<GeometryKernel> kernel_;
    Regeneration regen_;
    std::uint64_t regenKey_ = ~0ull;
    bool meshesDirty_ = true;
    void regenerateIfNeeded();
    std::uint64_t previewKey() const;
    struct FeatureEdit {
        bool active = false;
        bool isNew = true;
        Feature f;
        std::vector<Region> regions;  // the sketch's
        bool dragging = false;
        UINT32 dragId = kNoPointer;   // pointer dragging the arrow (kNoPointer - 1: the mouse)
        Vec2 dragStart;
        double startDepth = 0;
    };
    FeatureEdit edit_;
    void startFeature(FeatureKind kind);
    void editFeature(FeatureId id);
    void commitFeature();
    void cancelFeature();
    void deleteSelected();
    const Plane* editPlane() const;            // the edited feature's sketch plane
    bool arrowGeometry(Vec2& base, Vec2& tip, Vec3& baseW, Vec3& tipW) const;  // screen and world
    Rect depthLabelRect() const;
    bool onArrow(Vec2 p) const;
    bool featurePointerDown(Vec2 p, UINT32 id);
    bool featurePointerMove(Vec2 p, UINT32 id);
    bool featurePointerUp(Vec2 p, UINT32 id);
    void toggleRegionAt(Vec2 screenPx);
    void enterFeatureDepth();
    void drawFeatureEdit(Canvas& c);
    // 3D clean up of free ink, read against the view: bodies into sketches and extrudes.
    bool acceptViewBodies();
    // What a drawing read against the view rests on: the part, a solid, an
    // origin plane; else the plane through the origin facing the viewer.
    std::optional<double> restHit(const Ray3& ray, const ViewAxes& view) const;
    const Sketch* freeInkSketchInUse() const;  // ink() is a free ink sketch's
    // The 3D clean up preview as a true 3D wireframe (and the ink lifted onto
    // it), and kept 3D ink, through the live camera.
    void drawSuggestionsIn3D(Canvas& c);
    void drawKeptInk3D(Canvas& c);
    std::vector<StrokeId> strokesShownIn3D(SketchId sketch) const;
    bool keep3dInk_ = true;
    bool axisGuides_ = true;          // faint X / Y / Z lines while drawing on the 3D view
    void drawAxisGuides(Canvas& c);
    // ---- Direct3D ----
    D3DScene d3d_;
    GpuMesh gpuPart_, gpuPartEdges_, gpuSolids_, gpuSolidEdges_, gpuPlanes_, gpuPlaneEdges_, gpuHighlight_;
    Pick gpuHighlightFor_, gpuHoverFor_;
    GpuMesh gpuHover_;
    void updateGpuMeshes();
    void drawD3D();

    Ribbon ribbon_;
    ActionBar bar_;
    TabletInkRecognizer recognizer_;
    HWND textEdit_ = nullptr;
    HFONT textEditFont_ = nullptr;
    InkController::TextEditRequest textEditFor_;
    bool keepTextEditOpen_ = false;  // a picker is up: the text box losing focus doesn't close it
    UINT32 barPointerId_ = kNoPointer;
    bool barMouseDown_ = false;
    AppSettings settings_;        // %APPDATA%\pensketch\settings.json
    DisplayMetrics display_;      // pixels per mm on the glass, for touch sizes
    HMONITOR monitor_ = nullptr;
    UINT32 ribbonPointerId_ = kNoPointer;   // pen or finger pressed on the ribbon
    bool ribbonMouseDown_ = false;
    bool trackingMouseLeave_ = false;
    TouchGesture gesture_;  // fingers panning/zooming, or tapping a label
};

}  // namespace pensketch::win
