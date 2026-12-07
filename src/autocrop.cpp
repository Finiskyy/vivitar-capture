#include "autocrop.h"

#include <algorithm>
#include <cstdlib>

namespace {

// Mean luma of a size x size block.
int BlockMean(const uint8_t* y, int stride, int x0, int y0, int size) {
  int sum = 0;
  for (int j = 0; j < size; j++)
    for (int i = 0; i < size; i++) sum += y[size_t(y0 + j) * stride + x0 + i];
  return sum / (size * size);
}

// A line is picture (not border) when more than a small share of its samples are brighter than the threshold.
// Capture noise in the bars stays under the threshold; a few lit pixels of a dark game scene count as picture.
bool RowHasPicture(const uint8_t* y, int stride, int row, int x0, int x1, int thr) {
  int n = 0, lit = 0, step = std::max(1, (x1 - x0) / 384);
  const uint8_t* p = y + size_t(row) * stride;
  for (int x = x0; x < x1; x += step, n++)
    if (p[x] > thr) lit++;
  return lit >= std::max(3, n / 64);
}

bool ColHasPicture(const uint8_t* y, int stride, int col, int y0, int y1, int thr) {
  int n = 0, lit = 0, step = std::max(1, (y1 - y0) / 384);
  for (int r = y0; r < y1; r += step, n++)
    if (y[size_t(r) * stride + col] > thr) lit++;
  return lit >= std::max(3, n / 64);
}

// First index (from the edge) where `run` consecutive lines have picture, scanning at most `maxScan` lines.
// A stray bright line at the very edge (common on analog captures) doesn't stop the scan. -1 if none.
template <class F>
int FirstPicture(int maxScan, int run, F has) {
  int streak = 0;
  for (int i = 0; i < maxScan + run; i++) {
    if (has(i)) {
      if (++streak == run) return i - run + 1;
    } else
      streak = 0;
  }
  return -1;
}

}  // namespace

bool DetectBorders(const uint8_t* y, int w, int h, int stride, CropPx& out) {
  out = CropPx{};
  if (!y || w < 64 || h < 64) return false;
  // Black level from the corners (limited-range black is ~16, full-range ~0, analog cards often a little higher).
  int cs = std::max(4, std::min(w, h) / 64);
  int c[4] = {BlockMean(y, stride, 0, 0, cs), BlockMean(y, stride, w - cs, 0, cs), BlockMean(y, stride, 0, h - cs, cs),
              BlockMean(y, stride, w - cs, h - cs, cs)};
  int black = *std::min_element(c, c + 4);
  if (black > 60) return true;  // picture reaches the corners: no bars
  int thr = std::min(black, 40) + 22;

  // Each edge is measured along the middle half of the frame, so on-screen overlays or logos in a corner of the
  // bars (and dark corners of the game) don't move the edges.
  const int run = 4;
  int maxV = h * 3 / 10, maxH = w * 3 / 10;  // never crop more than 30% from a side
  int mx0 = w / 4, mx1 = w - w / 4, my0 = h / 4, my1 = h - h / 4;
  int t = FirstPicture(maxV, run, [&](int i) { return RowHasPicture(y, stride, i, mx0, mx1, thr); });
  int b = FirstPicture(maxV, run, [&](int i) { return RowHasPicture(y, stride, h - 1 - i, mx0, mx1, thr); });
  int l = FirstPicture(maxH, run, [&](int i) { return ColHasPicture(y, stride, i, my0, my1, thr); });
  int r = FirstPicture(maxH, run, [&](int i) { return ColHasPicture(y, stride, w - 1 - i, my0, my1, thr); });
  if (t < 0 || b < 0 || l < 0 || r < 0) return false;  // black or very dark frame: can't tell

  // Step a couple of pixels into the picture: the edge of an analog picture fades in over a pixel or two.
  auto inset = [](int v, int lim) { return v > 0 ? std::min(v + 2, lim) : 0; };
  out.t = inset(t, maxV);
  out.b = inset(b, maxV);
  out.l = inset(l, maxH);
  out.r = inset(r, maxH);
  return true;
}

void AutoCrop::Reset() {
  have_ = havePrev_ = false;
  cur_ = prev_ = CropPx{};
}

void AutoCrop::Feed(const uint8_t* y, int w, int h, int stride) {
  if (w != w_ || h != h_) {
    Reset();
    w_ = w;
    h_ = h;
  }
  CropPx d;
  if (!DetectBorders(y, w, h, stride, d)) return;
  if (!havePrev_) {
    prev_ = d;
    havePrev_ = true;
    return;
  }
  // Only act on what two detections in a row agree on (ignores one-off flashes and glitches).
  CropPx p = prev_;
  prev_ = d;
  CropPx agree{std::min(d.l, p.l), std::min(d.t, p.t), std::min(d.r, p.r), std::min(d.b, p.b)};
  if (!have_) {
    auto close = [](int a, int b) { return std::abs(a - b) <= 6; };
    if (!(close(d.l, p.l) && close(d.t, p.t) && close(d.r, p.r) && close(d.b, p.b))) return;
    cur_ = agree;
    have_ = true;
    return;
  }
  // Grow the visible area to cover any picture seen; never shrink it.
  cur_ = {std::min(cur_.l, agree.l), std::min(cur_.t, agree.t), std::min(cur_.r, agree.r), std::min(cur_.b, agree.b)};
}
