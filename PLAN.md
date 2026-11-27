# PenSample plan: native pen and ink on Windows 11 and Android

## Context

Frank wants to experiment with digital pens and ink on two devices:

- A Lenovo convertible running Windows 11, with a Windows Ink pen.
- A Samsung Galaxy Tab with an S Pen.

He chose native code on each device for the best pen feel: C++ Win32 on Windows, and Kotlin with Jetpack on Android. Cross-platform options were considered and set aside (see the end of this file).

The plan was written on a computer with no pen. Nothing has been built yet.

## Layout

```
pensample/
  PLAN.md, README.md, .gitignore, .gitattributes
  windows/   C++ Win32, Visual Studio 2022, x64
  android/   Kotlin, Android Studio, Gradle
  docs/      notes on findings (pen rates, latency, quirks)
```

## What each pen can do

| | Lenovo pen on Windows 11 (AES/MPP Windows Ink, Wacom on some models) | S Pen on Galaxy Tab (Wacom EMR) |
|---|---|---|
| Pressure | 1024 to 4096 levels, depending on the pen. The API gives 0 to 1024 | 4096 levels |
| Tilt | Usually yes (Lenovo Pen 2 and newer) | Only on recent Tabs (S7 and later, and not on every model) |
| Hover | Yes | Yes, with a long hover range |
| Buttons | A barrel button, often an eraser end too | One side button, no eraser end |
| Palm rejection | Windows ignores touch while the pen is near | Partly done by Android, but the app must ignore finger touches too |
| Power | AES pens need a battery | The pen needs none |

Find out on each device: the actual pressure levels, whether tilt works, and the report rate (expect roughly 133 to 240 Hz).

## Windows: Win32 Pointer API with Direct2D (C++)

### Input
- A plain Win32 window. Call `EnableMouseInPointer(FALSE)` so the mouse keeps its own messages.
- Handle `WM_POINTERDOWN`, `WM_POINTERUPDATE`, `WM_POINTERUP`, and `WM_POINTERENTER`/`WM_POINTERLEAVE` for hover (`IS_POINTER_INCONTACT_WPARAM` tells hover from contact).
- `GetPointerType` tells pen from touch (`PT_PEN`, `PT_TOUCH`, `PT_MOUSE`).
- `GetPointerPenInfoHistory` gives every point since the last message (the messages themselves are combined). From `POINTER_PEN_INFO`: `pressure` (0 to 1024), `tiltX`/`tiltY` (-90 to 90), `rotation`, and `penFlags` (`PEN_FLAG_BARREL`, `PEN_FLAG_INVERTED`, `PEN_FLAG_ERASER`). Each point's `pointerInfo.ptHimetricLocation` gives sub-pixel positions, and `PerformanceCount` gives its time.
- Ignore touch while the pen is in range.
- The app is per-monitor DPI aware (v2), so coordinates are real pixels.

### Drawing
- A Direct2D device context on a DXGI flip-model swap chain: `DXGI_SWAP_EFFECT_FLIP_DISCARD`, `DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT`, maximum frame latency 1.
- Each finished stroke is drawn once into a cached bitmap. Each frame copies the bitmap and draws only the stroke in progress.
- Strokes are variable-width ribbons: Catmull-Rom smoothing of the points, width from pressure (with a pressure curve), round caps.

### Later
- Compare with `InkPresenterDesktop` (`CoreInkPresenterHost` hosted in a Win32 window through DirectComposition), Microsoft's own low-latency ink renderer, side by side with the hand-built one.
- Handwriting recognition with `Windows.UI.Input.Inking.Analysis.InkAnalyzer` (through C++/WinRT).

## Android: Kotlin with Jetpack

### Input
- One custom `View` gets the full point stream. Call `requestUnbufferedDispatch(event)` on `ACTION_DOWN` so points aren't held back to the frame rate.
- Read `getHistoricalX/Y/Pressure/AxisValue` for every batched point, then the current point.
- `getToolType(i)` gives `TOOL_TYPE_STYLUS`, `TOOL_TYPE_ERASER` or `TOOL_TYPE_FINGER`. There's also `AXIS_PRESSURE`, `AXIS_TILT` (radians from upright), `AXIS_ORIENTATION` (radians), `BUTTON_STYLUS_PRIMARY` (the S Pen's side button), and `ACTION_HOVER_ENTER/MOVE/EXIT` through `onHoverEvent`/`onGenericMotionEvent`.
- Palm rejection: ignore finger touches while the pen is in range, and drop strokes that end with `FLAG_CANCELED` (Android 13+).

### Drawing
- `androidx.graphics:graphics-core`: `CanvasFrontBufferedRenderer` draws the stroke in progress straight to the front buffer, and finished strokes go to the double-buffered layer.
- `androidx.input:input-motionprediction`: `MotionEventPredictor` draws a short predicted tail that's replaced on the next event.
- Then compare `androidx.ink` (Google's Ink API: brushes, stroke geometry, rendering, `InProgressStrokesView`, saving strokes) with the hand-built renderer.

### Later
- ML Kit Digital Ink Recognition (`com.google.mlkit:digital-ink-recognition`): handwriting, shapes and emoji, on the device.
- The S Pen Remote SDK (Air Actions) only if remote button gestures turn out to be interesting. Samsung's old Pen SDK is deprecated.

## Milestones (on each device)

1. **Pen test bench.** A live readout of tool type, pressure, tilt, orientation, buttons, hover state and position, and points per second (raw events against history-expanded points). It logs to a CSV file for comparing the two pens.
2. **Basic ink.** Pressure-width strokes, an eraser (the pen's eraser end on Windows, the side button on the S Pen), undo, and clear.
3. **Low latency.** Measure first: film the line following the pen with a phone in slow motion and count frames. Then add front-buffer rendering (Android) or the waitable swap chain (Windows), and prediction.
4. **Save and load.** A shared JSON stroke format (each stroke a list of points with x, y, t, pressure, tiltX, tiltY) so strokes move between the two apps.
5. **Extras.** Handwriting recognition (ML Kit on Android, `InkAnalyzer` on Windows), and the platform ink stacks (InkPresenter, androidx.ink) compared against the hand-built renderers.

## Verification

Each milestone is checked by hand with the pen on its device. Write the event rates, pressure ranges, tilt behaviour and latency figures in `docs\`.

## Options considered and set aside

**Windows**
- UWP `InkCanvas`/`InkToolbar`/`InkPresenter`: the most ink built in and good latency, but UWP only gets maintenance now. WinUI 3 went for years without an `InkCanvas`, so check its current status before using it.
- WPF `InkCanvas`: mature and easy, but more latency and an old stylus stack with quirks.

**Cross-platform**
- Web Pointer Events (pressure, tilt, `getCoalescedEvents`, `getPredictedEvents`, Delegated Ink Trail on Windows): one codebase with no install, but more latency than native.
- Qt (`QTabletEvent`): C++ on both, but building for Android with Qt is heavy and its pen support there has been patchy.
- Flutter, Unity, .NET MAUI and Avalonia: each gives pen data, but none has an ink stack, and MAUI's pen support is thin.
