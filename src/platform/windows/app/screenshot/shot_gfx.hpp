#pragma once
// Screenshot module — Windows graphics services without UI windows:
//   * GdiCaptureBackend  : one frozen frame of the virtual desktop (BGRA, alpha forced to 255)
//   * draw_annotation()  : the single drawing routine used by preview AND export
//   * render_final()     : CapturedFrame + crop + annotations -> FinalRaster (shared compositor)
//   * WIC exporter       : PNG / JPEG / BMP, temp file + atomic replace, commit gate
//   * ClipboardService   : CF_DIB 24bpp + "PNG" + CF_UNICODETEXT, bounded non-blocking retry
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "shot_core.hpp"

namespace bgtv::shot {

template <class T>
struct ComPtr {
    T* p = nullptr;
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { reset(); }
    void reset() { if (p) { p->Release(); p = nullptr; } }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
    T* get() const { return p; }
};

// ---- capture ----------------------------------------------------------------------------------
struct WindowRect {
    RectPx rect;  // SnapshotPx (visible frame bounds)
    std::wstring title;
};
struct CapturedFrame {
    Raster pixels;              // immutable after capture
    CoordinateMapper map;       // origin + monitors (SnapshotPx)
    std::vector<WindowRect> windows;  // top-level windows at capture time, top-most first
    std::uint64_t capture_id = 0;
};
struct CaptureResult {
    bool ok = false;
    std::wstring error;
};
class ICaptureBackend {
public:
    virtual ~ICaptureBackend() = default;
    virtual CaptureResult capture(CapturedFrame& out, const std::vector<HWND>& exclude_windows) = 0;
};
// screen DC + compatible memory DC + top-down 32bpp DIB section + BitBlt(SRCCOPY|CAPTUREBLT).
class GdiCaptureBackend final : public ICaptureBackend {
public:
    CaptureResult capture(CapturedFrame& out, const std::vector<HWND>& exclude_windows) override;
};
CoordinateMapper current_desktop_map();

// ---- drawing / compositor ---------------------------------------------------------------------
struct Gfx {
    static Gfx& get();  // process-wide multi-threaded D2D factory + shared DWrite factory
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dwrite = nullptr;
    ID2D1StrokeStyle* round = nullptr;
    ID2D1StrokeStyle* dash = nullptr;  // UI only (text box frame)
};
// Draws one committed or in-progress annotation in SnapshotPx onto rt (whose transform maps
// SnapshotPx to target pixels). Mosaic is pixel work and is NOT drawn here (see render_final);
// draw_mosaic_preview() shows its outline only.
void draw_annotation(ID2D1RenderTarget* rt, const Annotation& a);
void draw_mosaic_preview(ID2D1RenderTarget* rt, const Annotation& a, float ui_scale);
bool measure_text(Annotation& a);  // sets text_w / text_h from the same DirectWrite layout used to draw
// Live text editing drawn on the overlay with the export layout: caret / selection geometry
// (SnapshotPx) for UTF-16 positions, and the text position under a point.
struct TextGeometry {
    std::vector<D2D1_RECT_F> selection;
    D2D1_RECT_F caret{};
};
bool text_geometry(const Annotation& a, UINT32 sel_start, UINT32 sel_end, TextGeometry& out);
UINT32 text_position_at(const Annotation& a, PointF p);
struct RenderResult {
    bool ok = false;
    Raster raster;  // crop-sized, opaque BGRA8
    std::wstring error;
};
// Shared compositor for Copy / Save / Pin / Finish and for the preview cache.
RenderResult render_final(const Raster& source, const RectPx& crop, const std::vector<Annotation>& items);

// ---- export -----------------------------------------------------------------------------------
HRESULT encode_to_stream(IWICImagingFactory* wic, const Raster& r, ImageFormat f, double jpeg_quality, IStream* out);
std::vector<std::uint8_t> encode_png_bytes(const Raster& r);  // empty on failure
struct SaveOutcome {
    bool ok = false;
    bool cancelled = false;
    std::wstring error;
};
// Encodes to "<dest>.<random>.tmp" in the same folder, then asks commit_gate() (serialised with
// cancellation) and only then replaces dest. The old file is never deleted first; temp is removed
// on any failure or cancel. Requires COM on the calling thread.
SaveOutcome save_atomic(const Raster& r, const std::wstring& dest, ImageFormat f, double jpeg_quality,
                        const std::function<bool()>& commit_gate);
bool decode_file(const std::wstring& path, Raster& out);  // tests / verification

// ---- clipboard --------------------------------------------------------------------------------
struct ClipPayload {
    std::vector<std::uint8_t> dib;  // CF_DIB
    std::vector<std::uint8_t> png;  // registered "PNG" (optional extra)
    std::wstring text;              // CF_UNICODETEXT
};
class ClipboardService {
public:
    using Done = std::function<void(bool ok, const std::wstring& error)>;
    static ClipboardService& get();
    void init(HINSTANCE inst);
    void shutdown();
    // Queues a write. still_valid() is re-checked right before EmptyClipboard (cancel-safe).
    // Busy clipboard: up to kRetries attempts, kRetryMs apart, via a timer (never Sleep).
    void submit(ClipPayload payload, std::function<bool()> still_valid, Done done);
    // Bumped on every successful commit: an older pending restore must compare and give up.
    std::uint64_t generation() const { return generation_.load(); }
    DWORD last_sequence() const { return last_sequence_; }
    static constexpr int kRetries = 20, kRetryMs = 50;

private:
    struct Job {
        ClipPayload payload;
        std::function<bool()> still_valid;
        Done done;
        int attempts = 0;
    };
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    void pump();
    enum class Try { Done, Busy };
    Try attempt(Job& j);
    HWND hwnd_ = nullptr;
    std::deque<Job> q_;
    bool timer_ = false;
    std::atomic<std::uint64_t> generation_{0};
    DWORD last_sequence_ = 0;
};

}  // namespace bgtv::shot
