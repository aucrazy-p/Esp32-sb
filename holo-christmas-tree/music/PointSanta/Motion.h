#pragma once
#include <math.h>
#include <stdint.h>

// Accelerometer samples are in g. Steering follows gravity, while the tap
// detector measures short excursions from a recent three-axis baseline.
struct TapEvent {
  int column;
  float dx, dz, rollRate;
};

class Motion {
  float gravityX = 0;
  float baseX = 0, baseY = 0, baseZ = 0, pulsePeak2 = 0;
  uint32_t previous = 0, quietSince = 0, pulseStart = 0, lastTap = 0;
  bool initialized = false, armed = false, inPulse = false;
  float baseRollRate = 0, firstX = 0, firstZ = 0, firstRoll = 0;
  float firstPeak2 = 0;

  int estimateTapColumn() const {
    // Rotation 0 uses +accelerometer X for right-down tilt. On a frontal tap
    // the first change in roll rate times the normal acceleration indicates side.
    // A lateral knock instead pushes the case away from the struck edge.
    const float normal = fabsf(firstZ);
    const float lateral = fabsf(firstX);
    if (normal > .045f && normal >= 1.25f * lateral) {
      // A front-centre tap also rocks the enclosure. Require rotation that
      // is significant relative to the strength of this particular impact.
      const float sideRoll = fmaxf(4.5f, 22.f * normal);
      if (fabsf(firstRoll) > sideRoll)
        return firstRoll * firstZ > 0 ? 186 : 54;
      if (lateral < .037f || lateral < normal * .5f)
        return 120;
      return firstX > 0 ? 186 : 54;
    }
    if (lateral > .037f && firstX * firstX > .22f * firstPeak2)
      return firstX > 0 ? 186 : 54;
    return 120;
  }

public:
  float tilt = 0, transient2 = 0;

  TapEvent tap = {120, 0, 0, 0};

  bool sample(float x, float y, float z, uint32_t now, float rollRate = 0) {
    if (!initialized || now - previous > 100) {
      initialized = true;
      baseRollRate = rollRate;
      gravityX = baseX = x;
      baseY = y;
      baseZ = z;
      previous = quietSince = now;
      armed = inPulse = false;
      transient2 = 0;
      return false;
    }

    const uint32_t dt = now - previous;
    previous = now;
    const float delta = fabsf(sqrtf(x * x + y * y + z * z) - 1.f);
    if (delta < .22f)
      gravityX += (x - gravityX) * dt / (130.f + dt);
    const float steer = fminf(1, fmaxf(0, (fabsf(gravityX) - .045f) / .955f));
    tilt = copysignf(steer, gravityX);

    const float dx = x - baseX, dy = y - baseY, dz = z - baseZ;
    transient2 = dx * dx + dy * dy + dz * dz;
    constexpr float onset2 = .045f * .045f, tap2 = .09f * .09f;
    if (armed && !inPulse && transient2 >= onset2) {
      inPulse = true;
      armed = false;
      pulsePeak2 = transient2;
      pulseStart = now;
      firstX = dx;
      firstZ = dz;
      firstPeak2 = transient2;
      firstRoll = rollRate - baseRollRate;
    }
    if (inPulse) {
      // Freeze the pre-impact reference so a tap spanning multiple samples
      // accumulates its full amplitude. A held orientation cannot rearm here.
      // Only the first lobe carries the incoming direction. Later ringing and
      // the release are still used by the existing tap detector.
      if (now - pulseStart <= 12 && dx * firstX + dz * firstZ >= 0) {
        if (transient2 > firstPeak2) {
          firstX = dx;
          firstZ = dz;
          firstPeak2 = transient2;
        }
        const float roll = rollRate - baseRollRate;
        if (fabsf(roll) > fabsf(firstRoll))
          firstRoll = roll;
      }
      pulsePeak2 = fmaxf(pulsePeak2, transient2);
      const float release2 = fminf(.08f * .08f, fmaxf(.032f * .032f, .16f * pulsePeak2));
      const bool returned = transient2 < release2 && delta < .15f;
      if (now - pulseStart <= 120 && !returned)
        return false;
      inPulse = false;
      quietSince = now;
      const int column = estimateTapColumn();
      const bool axialCentre =
          column == 120 && fabsf(firstZ) > .055f && firstZ * firstZ >= firstPeak2 * .65f;
      const float requiredPeak2 = (axialCentre || column != 120) ? .065f * .065f : tap2;
      if (returned && now - pulseStart <= 120 && pulsePeak2 >= requiredPeak2) {
        tap = {column, firstX, firstZ, firstRoll};
        lastTap = now;
        return true;
      }
    }
    const float follow = dt / (28.f + dt);
    baseRollRate += (rollRate - baseRollRate) * follow;
    baseX += dx * follow;
    baseY += dy * follow;
    baseZ += dz * follow;
    if (delta > .15f || transient2 >= onset2) {
      quietSince = now;
      armed = false;
    } else if (now - quietSince >= 35 && now - lastTap >= 115) {
      armed = true;
    }
    return false;
  }
};
