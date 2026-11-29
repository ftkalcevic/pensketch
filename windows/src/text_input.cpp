#include "text_input.h"

#include <ole2.h>
#include <msinkaut.h>
#include <msinkaut_i.c>
#include <oleauto.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdio>
#include <sstream>

#include "display_metrics.h"  // widenUtf8 / narrowUtf8

using Microsoft::WRL::ComPtr;

namespace pensketch::win {

namespace {

std::string fromBstr(BSTR b) {
    if (!b) return {};
    return narrowUtf8(std::wstring(b, SysStringLen(b)));
}

std::wstring hresultText(const wchar_t* what, HRESULT hr) {
    wchar_t buf[160];
    std::swprintf(buf, 160, L"%ls failed (0x%08lX)", what, static_cast<unsigned long>(hr));
    return buf;
}

}  // namespace

std::vector<std::string> TabletInkRecognizer::recognize(const std::vector<Stroke>& strokes, TextHint hint) {
    error_.clear();
    std::vector<std::string> out;
    if (strokes.empty()) return out;
    ComPtr<IInkDisp> ink;
    HRESULT hr = CoCreateInstance(CLSID_InkDisp, nullptr, CLSCTX_INPROC_SERVER, IID_IInkDisp,
                                  reinterpret_cast<void**>(ink.GetAddressOf()));
    if (FAILED(hr)) {
        error_ = hresultText(L"Creating the ink object", hr);
        return out;
    }
    // Ink space is HIMETRIC: hundredths of a millimetre, as our strokes are in mm.
    for (const auto& s : strokes) {
        if (s.points.empty()) continue;
        const ULONG n = static_cast<ULONG>(s.points.size() * 2);
        SAFEARRAY* sa = SafeArrayCreateVector(VT_I4, 0, n);
        if (!sa) continue;
        LONG* data = nullptr;
        SafeArrayAccessData(sa, reinterpret_cast<void**>(&data));
        for (std::size_t i = 0; i < s.points.size(); ++i) {
            data[2 * i] = static_cast<LONG>(s.points[i].pos.x * 100.0);
            data[2 * i + 1] = static_cast<LONG>(s.points[i].pos.y * 100.0);
        }
        SafeArrayUnaccessData(sa);
        VARIANT packets;
        VariantInit(&packets);
        packets.vt = VT_ARRAY | VT_I4;
        packets.parray = sa;
        VARIANT desc;
        VariantInit(&desc);
        ComPtr<IInkStrokeDisp> stroke;
        ink->CreateStroke(packets, desc, stroke.GetAddressOf());
        VariantClear(&packets);
    }
    ComPtr<IInkStrokes> inkStrokes;
    if (FAILED(hr = ink->get_Strokes(inkStrokes.GetAddressOf()))) {
        error_ = hresultText(L"Getting the strokes", hr);
        return out;
    }
    ComPtr<IInkRecognizerContext> ctx;
    hr = CoCreateInstance(CLSID_InkRecognizerContext, nullptr, CLSCTX_INPROC_SERVER, IID_IInkRecognizerContext,
                          reinterpret_cast<void**>(ctx.GetAddressOf()));
    if (FAILED(hr)) {
        error_ = hresultText(L"Creating the recognizer", hr);
        return out;
    }
    if (hint == TextHint::Number) {
        BSTR f = SysAllocString(L"NUMBER");  // the "number" factoid: digits, signs, decimal point
        ctx->put_Factoid(f);
        SysFreeString(f);
    }
    if (FAILED(hr = ctx->putref_Strokes(inkStrokes.Get()))) {
        error_ = hresultText(L"Giving the recognizer the strokes", hr);
        return out;
    }
    InkRecognitionStatus status{};
    ComPtr<IInkRecognitionResult> result;
    if (FAILED(hr = ctx->Recognize(&status, result.GetAddressOf())) || !result) {
        error_ = hresultText(L"Recognizing", hr);
        return out;
    }
    BSTR top = nullptr;
    if (SUCCEEDED(result->get_TopString(&top))) {
        out.push_back(fromBstr(top));
        SysFreeString(top);
    }
    ComPtr<IInkRecognitionAlternates> alts;
    if (SUCCEEDED(result->AlternatesFromSelection(0, -1, 8, alts.GetAddressOf())) && alts) {
        long count = 0;
        alts->get_Count(&count);
        for (long i = 0; i < count; ++i) {
            ComPtr<IInkRecognitionAlternate> alt;
            if (FAILED(alts->Item(i, alt.GetAddressOf())) || !alt) continue;
            BSTR s = nullptr;
            if (SUCCEEDED(alt->get_String(&s))) {
                const std::string t = fromBstr(s);
                SysFreeString(s);
                bool dup = false;
                for (const auto& o : out) dup = dup || o == t;
                if (!dup && !t.empty()) out.push_back(t);
            }
        }
    }
    ctx->putref_Strokes(nullptr);
    return out;
}

std::vector<std::wstring> recognizerNames() {
    std::vector<std::wstring> names;
    ComPtr<IInkRecognizers> recs;
    if (FAILED(CoCreateInstance(CLSID_InkRecognizers, nullptr, CLSCTX_INPROC_SERVER, IID_IInkRecognizers,
                                reinterpret_cast<void**>(recs.GetAddressOf()))))
        return names;
    long n = 0;
    recs->get_Count(&n);
    for (long i = 0; i < n; ++i) {
        ComPtr<IInkRecognizer> r;
        if (FAILED(recs->Item(i, r.GetAddressOf())) || !r) continue;
        BSTR name = nullptr;
        if (SUCCEEDED(r->get_Name(&name))) {
            names.emplace_back(name, SysStringLen(name));
            SysFreeString(name);
        }
    }
    return names;
}

std::wstring recognizerTrialReport(const std::vector<Stroke>& strokes) {
    std::wostringstream o;
    o << L"PenSketch handwriting test\r\n\r\n";
    o << L"Strokes: " << strokes.size() << L"\r\n";
    const Rect b = inkBounds(strokes);
    if (!b.empty()) {
        wchar_t buf[120];
        std::swprintf(buf, 120, L"Writing size: %.1f x %.1f mm\r\n", b.width(), b.height());
        o << buf;
    }
    o << L"\r\nInstalled recognizers:\r\n";
    for (const auto& n : recognizerNames()) o << L"   " << n << L"\r\n";
    o << L"\r\n";
    auto line = [&](const wchar_t* name, const std::vector<std::string>& got, double ms, const std::wstring& err) {
        wchar_t head[120];
        std::swprintf(head, 120, L"%ls (%.0f ms): ", name, ms);
        o << head;
        if (!err.empty()) o << L"error: " << err;
        else if (got.empty()) o << L"(nothing recognized)";
        for (std::size_t i = 0; i < got.size(); ++i) o << (i ? L"  |  " : L"") << widenUtf8(got[i]);
        o << L"\r\n";
    };
    using clock = std::chrono::steady_clock;
    {
        TabletInkRecognizer r;
        auto t0 = clock::now();
        auto got = r.recognize(strokes, TextHint::Any);
        line(L"Tablet PC recognizer, text", got,
             std::chrono::duration<double, std::milli>(clock::now() - t0).count(), r.lastError());
        t0 = clock::now();
        got = r.recognize(strokes, TextHint::Number);
        line(L"Tablet PC recognizer, number", got,
             std::chrono::duration<double, std::milli>(clock::now() - t0).count(), r.lastError());
    }
    {
        std::wstring err;
        auto t0 = clock::now();
        auto got = recognizeWinRT(strokes, err);
        line(L"Windows.UI.Input.Inking recognizer", got,
             std::chrono::duration<double, std::milli>(clock::now() - t0).count(), err);
    }
    o << L"\r\nThe app uses the Tablet PC recognizer (text, or number for dimensions later).\r\n";
    return o.str();
}

}  // namespace pensketch::win
