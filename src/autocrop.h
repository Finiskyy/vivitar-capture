#pragma once
#include <cstdint>

// Black border sizes in source pixels.
struct CropPx {
  int l = 0, t = 0, r = 0, b = 0;
  bool Any() const { return l || t || r || b; }
  bool operator==(const CropPx& o) const { return l == o.l && t == o.t && r == o.r && b == o.b; }
};

// Finds the black bars around the picture in an 8-bit luma plane (pillarbox, letterbox or both, e.g. a PS2's
// 4:3 picture inside a 1080p capture). Returns false when the frame can't tell (black or very dark).
bool DetectBorders(const uint8_t* y, int w, int h, int stride, CropPx& out);

// Turns per-frame detections into a stable crop. The crop only ever gets smaller (shows more picture) on its own,
// so a dark scene can't cut into the game; Reset() (or a resolution change) starts detection again.
class AutoCrop {
 public:
  void Reset();
  // Luma plane of a new frame (NV12: the first w*h bytes).
  void Feed(const uint8_t* y, int w, int h, int stride);
  bool Valid() const { return have_; }
  CropPx Crop() const { return cur_; }
  int W() const { return w_; }
  int H() const { return h_; }

 private:
  int w_ = 0, h_ = 0;
  bool have_ = false, havePrev_ = false;
  CropPx cur_, prev_;
};
