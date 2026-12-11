#pragma once

// The two aim controls share a scale, not a dead zone or movement speed.
namespace Sam3DSAim {
constexpr int MinPercent = 50;
constexpr int MaxPercent = 200;
constexpr int Step = 10;
constexpr int MaxPosition = (MaxPercent-MinPercent)/Step;
constexpr float DefaultStylus = 0.35f;

inline int PercentForPosition(int pos) {
  pos=pos<0 ? 0 : pos>MaxPosition ? MaxPosition : pos;
  return MinPercent+Step*pos;
}
inline int BoundPercent(int pct) {
  return pct<MinPercent ? MinPercent : pct>MaxPercent ? MaxPercent : pct;
}
inline int PositionForPercent(int pct) {
  return (BoundPercent(pct)-MinPercent+Step/2)/Step;
}
inline float StylusForPosition(int pos) {
  return DefaultStylus*(float(PercentForPosition(pos))*0.01f);
}
inline float BoundStylus(float speed) {
  // Retain the previous exact default; reject unordered/invalid input.
  if (!(speed>=0.0f)) return DefaultStylus;
  const float min=DefaultStylus*0.5f, max=DefaultStylus*2.0f;
  return speed<min ? min : speed>max ? max : speed;
}
inline int PositionForStylus(float speed) {
  return PositionForPercent(int(BoundStylus(speed)*100.0f/DefaultStylus+0.5f));
}
inline float CStickScale(int pct) {
  // Division by 100 preserves an exact scale of one at the default.
  return float(BoundPercent(pct))/100.0f;
}
}
