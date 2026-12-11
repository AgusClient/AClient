#include "ax30.h"

#include <algorithm>
#include <cmath>

// =========================================================================
// aX30 Engine - Formula Original
// =========================================================================
namespace aX30
{
	namespace
	{
		constexpr int PING_RING_SIZE = 16;

		int s_aPingHistory[PING_RING_SIZE] = {0};
		int s_PingHistoryIndex = 0;
		int s_PingHistoryCount = 0;

		// O(1) running accumulators (int64_t prevents any precision drift)
		int64_t s_PingSum = 0;
		int64_t s_PingSqSum = 0;
	}

	vec2 EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, float Fraction)
	{
		const float t = std::clamp(Fraction, 0.0f, 1.0f);

		if(std::isnan(Fraction) || std::isinf(Fraction) ||
		   std::isnan(P0.x) || std::isnan(P0.y) || std::isnan(P1.x) || std::isnan(P1.y))
			return P0;

		if(distance(P0, P1) > 256.0f || distance(P_prev, P0) > 256.0f || distance(P1, P_next) > 256.0f)
			return mix(P0, P1, t);

		// Horner matrix evaluation for Hermite / Catmull-Rom cubic spline (formula original)
		const vec2 c3 = (P0 - P1) * 1.5f + (P_next - P_prev) * 0.5f;
		const vec2 c2 = P_prev - P0 * 2.5f + P1 * 2.0f - P_next * 0.5f;
		const vec2 c1 = (P1 - P_prev) * 0.5f;
		const vec2 c0 = P0;

		return ((c3 * t + c2) * t + c1) * t + c0;
	}

	void UpdatePingSample(int PingMs)
	{
		if(PingMs <= 0 || PingMs > 2000)
			return;

		if(s_PingHistoryCount == PING_RING_SIZE)
		{
			const int64_t oldPing = s_aPingHistory[s_PingHistoryIndex];
			s_PingSum -= oldPing;
			s_PingSqSum -= oldPing * oldPing;
		}
		else
		{
			s_PingHistoryCount++;
		}

		s_aPingHistory[s_PingHistoryIndex] = PingMs;
		s_PingHistoryIndex = (s_PingHistoryIndex + 1) % PING_RING_SIZE;

		const int64_t newPing = PingMs;
		s_PingSum += newPing;
		s_PingSqSum += newPing * newPing;
	}

	float GetAdaptiveLatencyOffset()
	{
		if(s_PingHistoryCount < 4)
			return 0.0f;

		const double inv = 1.0 / (double)s_PingHistoryCount;
		const double avg = (double)s_PingSum * inv;
		const double var = ((double)s_PingSqSum * inv) - (avg * avg);

		const float delta = (float)std::sqrt(std::max(0.0, var));
		if(std::isnan(delta) || std::isinf(delta))
			return 0.0f;

		return std::clamp(delta * 0.05f, 0.0f, 0.35f);
	}
}

// =========================================================================
// aX30 2.0 Engine (aXv2)
// =========================================================================
namespace aX30v2
{
	namespace
	{
		constexpr int TIMING_RING_SIZE = 64;
		constexpr int PING_FALLBACK_SIZE = 16;

		// High-resolution RTT + server input margin samples from NETMSG_INPUTTIMING (~50 Hz)
		float s_aRttMs[TIMING_RING_SIZE] = {0.0f};
		float s_aInputMarginMs[TIMING_RING_SIZE] = {0.0f};
		int s_TimingIndex = 0;
		int s_TimingCount = 0;
		double s_RttSum = 0.0;
		double s_RttSqSum = 0.0;
		int s_TightMarginCount = 0;

		// High-resolution snapshot inter-arrival jitter (~25-50 Hz)
		float s_aSnapJitterMs[TIMING_RING_SIZE] = {0.0f};
		int s_SnapJitterIndex = 0;
		int s_SnapJitterCount = 0;
		int64_t s_LastSnapTicks = 0;
		double s_SnapJitterSqSum = 0.0;

		// Deduplicated scoreboard ping fallback when NETMSG_INPUTTIMING is unavailable
		int s_aPingHistory[PING_FALLBACK_SIZE] = {0};
		int s_PingHistoryIndex = 0;
		int s_PingHistoryCount = 0;
		int s_LastPingSample = -1;
		int64_t s_PingSum = 0;
		int64_t s_PingSqSum = 0;

		// Frame-rate-independent smoothed adaptive offset (ticks)
		float s_TargetOffsetTicks = 0.0f;
		float s_SmoothedOffsetTicks = 0.0f;
		bool s_OffsetInitialized = false;

		float EvalMonotoneHermite1D(float p_prev, float p0, float p1, float p_next, float v0, float v1, bool has_vel, float t)
		{
			const float delta = p1 - p0;
			if(std::fabs(delta) < 1e-4f)
				return p0;

			const float d_prev = p0 - p_prev;
			const float d_next = p_next - p1;

			// Geometric secant tangents with zero-slope clamping at local extrema (bounce/wall-stop)
			float m0_geom = (d_prev * delta > 0.0f) ? 0.5f * (d_prev + delta) : delta;
			float m1_geom = (delta * d_next > 0.0f) ? 0.5f * (delta + d_next) : delta;
			if(d_prev * delta < 0.0f)
				m0_geom = 0.0f;
			if(delta * d_next < 0.0f)
				m1_geom = 0.0f;

			float m0 = m0_geom;
			float m1 = m1_geom;
			if(has_vel && !std::isnan(v0) && !std::isinf(v0) && !std::isnan(v1) && !std::isinf(v1))
			{
				// Blend geometric secant slope with exact CCharacterCore per-tick velocity
				m0 = 0.65f * m0_geom + 0.35f * v0;
				m1 = 0.65f * m1_geom + 0.35f * v1;
			}

			// Enforce Fritsch-Carlson monotonicity (no overshoot past P0 or P1)
			if(m0 * delta <= 0.0f)
				m0 = 0.0f;
			if(m1 * delta <= 0.0f)
				m1 = 0.0f;

			const float inv_delta = 1.0f / delta;
			const float alpha = m0 * inv_delta;
			const float beta = m1 * inv_delta;
			const float radius_sq = alpha * alpha + beta * beta;
			if(radius_sq > 9.0f)
			{
				const float tau = 3.0f / std::sqrt(radius_sq);
				m0 = tau * alpha * delta;
				m1 = tau * beta * delta;
			}

			// Cubic Hermite basis in Horner form
			const float c3 = 2.0f * (p0 - p1) + m0 + m1;
			const float c2 = 3.0f * (p1 - p0) - 2.0f * m0 - m1;
			const float c1 = m0;
			const float c0 = p0;
			return ((c3 * t + c2) * t + c1) * t + c0;
		}

		// O(1) constant-time target offset evaluation
		float ComputeTargetOffsetTicks()
		{
			float rttStdMs = 0.0f;
			float latePressure = 0.0f;
			bool hasHighResTiming = false;

			if(s_TimingCount >= 6)
			{
				hasHighResTiming = true;
				const double invCount = 1.0 / (double)s_TimingCount;
				const double meanRtt = s_RttSum * invCount;
				const double varRtt = (s_RttSqSum * invCount) - (meanRtt * meanRtt);

				rttStdMs = (float)std::sqrt(std::max(0.0, varRtt));
				latePressure = (float)s_TightMarginCount / (float)s_TimingCount;
			}

			float snapStdMs = 0.0f;
			if(s_SnapJitterCount >= 6)
			{
				const double varSnap = s_SnapJitterSqSum / (double)s_SnapJitterCount;
				snapStdMs = (float)std::sqrt(std::max(0.0, varSnap));
			}

			if(hasHighResTiming || s_SnapJitterCount >= 6)
			{
				// 1 game tick at 50 Hz = 20.0 ms. Convert combined network jitter + late-margin pressure to ticks.
				const float combinedJitterMs = hasHighResTiming ? (0.70f * rttStdMs + 0.30f * snapStdMs) : snapStdMs;
				const float jitterTicks = (combinedJitterMs / 20.0f) * 0.65f;
				const float marginPenaltyTicks = latePressure * 0.18f;
				const float target = jitterTicks + marginPenaltyTicks;
				if(std::isnan(target) || std::isinf(target))
					return 0.0f;
				return std::clamp(target, 0.0f, 0.35f);
			}

			// Fallback to O(1) deduplicated scoreboard ping variance
			if(s_PingHistoryCount < 4)
				return 0.0f;

			const double inv = 1.0 / (double)s_PingHistoryCount;
			const double avg = (double)s_PingSum * inv;
			const double var = ((double)s_PingSqSum * inv) - (avg * avg);

			const float delta = (float)std::sqrt(std::max(0.0, var));
			if(std::isnan(delta) || std::isinf(delta))
				return 0.0f;

			return std::clamp((delta / 20.0f) * 0.65f, 0.0f, 0.35f);
		}
	} // namespace

	void Reset()
	{
		s_TimingIndex = 0;
		s_TimingCount = 0;
		s_RttSum = 0.0;
		s_RttSqSum = 0.0;
		s_TightMarginCount = 0;

		s_SnapJitterIndex = 0;
		s_SnapJitterCount = 0;
		s_LastSnapTicks = 0;
		s_SnapJitterSqSum = 0.0;

		s_PingHistoryIndex = 0;
		s_PingHistoryCount = 0;
		s_LastPingSample = -1;
		s_PingSum = 0;
		s_PingSqSum = 0;

		s_TargetOffsetTicks = 0.0f;
		s_SmoothedOffsetTicks = 0.0f;
		s_OffsetInitialized = false;
	}

	vec2 EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, vec2 Vel0, vec2 Vel1, bool HasVel, float Fraction)
	{
		if(std::isnan(Fraction) || std::isinf(Fraction) ||
		   std::isnan(P0.x) || std::isnan(P0.y) || std::isnan(P1.x) || std::isnan(P1.y))
			return P0;

		const float t = std::clamp(Fraction, 0.0f, 1.0f);

		const float segDist = distance(P0, P1);
		if(segDist > 320.0f)
			return P1; // Teleporter transition: snap cleanly without cross-map streak
		if(segDist > 256.0f)
			return mix(P0, P1, t);

		// Isolate neighbor teleports so adjacent discontinuities only flatten the local tangent
		if(std::isnan(P_prev.x) || std::isnan(P_prev.y) || distance(P_prev, P0) > 256.0f)
			P_prev = P0;
		if(std::isnan(P_next.x) || std::isnan(P_next.y) || distance(P1, P_next) > 256.0f)
			P_next = P1;

		return vec2(
			EvalMonotoneHermite1D(P_prev.x, P0.x, P1.x, P_next.x, Vel0.x, Vel1.x, HasVel, t),
			EvalMonotoneHermite1D(P_prev.y, P0.y, P1.y, P_next.y, Vel0.y, Vel1.y, HasVel, t));
	}

	vec2 EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, float Fraction)
	{
		return EvaluateTrajectory(P_prev, P0, P1, P_next, vec2(0.0f, 0.0f), vec2(0.0f, 0.0f), false, Fraction);
	}

	void UpdateNetworkTiming(float RttMs, float InputMarginMs)
	{
		if(std::isnan(RttMs) || std::isinf(RttMs) || RttMs <= 0.0f || RttMs > 2000.0f)
			return;
		if(std::isnan(InputMarginMs) || std::isinf(InputMarginMs))
			InputMarginMs = 0.0f;

		const float clampedMargin = std::clamp(InputMarginMs, -500.0f, 500.0f);

		if(s_TimingCount == TIMING_RING_SIZE)
		{
			const double oldRtt = (double)s_aRttMs[s_TimingIndex];
			s_RttSum -= oldRtt;
			s_RttSqSum -= oldRtt * oldRtt;
			if(s_aInputMarginMs[s_TimingIndex] < 4.0f)
				s_TightMarginCount--;
		}
		else
		{
			s_TimingCount++;
		}

		s_aRttMs[s_TimingIndex] = RttMs;
		s_aInputMarginMs[s_TimingIndex] = clampedMargin;
		s_TimingIndex = (s_TimingIndex + 1) % TIMING_RING_SIZE;

		const double newRtt = (double)RttMs;
		s_RttSum += newRtt;
		s_RttSqSum += newRtt * newRtt;
		if(clampedMargin < 4.0f)
			s_TightMarginCount++;

		s_TargetOffsetTicks = ComputeTargetOffsetTicks();
	}

	void UpdateSnapshotArrival(int64_t NowTicks, int64_t Freq, int TickDelta, int TickSpeed)
	{
		if(Freq <= 0 || TickSpeed <= 0 || NowTicks <= 0)
			return;

		if(s_LastSnapTicks > 0 && TickDelta > 0 && TickDelta <= 10)
		{
			const float dtMs = (float)((double)(NowTicks - s_LastSnapTicks) * 1000.0 / (double)Freq);
			const float expectedMs = (1000.0f * (float)TickDelta) / (float)TickSpeed;
			const float jitterMs = dtMs - expectedMs;
			if(!std::isnan(jitterMs) && !std::isinf(jitterMs) && std::fabs(jitterMs) < 250.0f)
			{
				if(s_SnapJitterCount == TIMING_RING_SIZE)
				{
					const double oldJitter = (double)s_aSnapJitterMs[s_SnapJitterIndex];
					s_SnapJitterSqSum -= oldJitter * oldJitter;
				}
				else
				{
					s_SnapJitterCount++;
				}

				s_aSnapJitterMs[s_SnapJitterIndex] = jitterMs;
				s_SnapJitterIndex = (s_SnapJitterIndex + 1) % TIMING_RING_SIZE;

				const double newJitter = (double)jitterMs;
				s_SnapJitterSqSum += newJitter * newJitter;

				s_TargetOffsetTicks = ComputeTargetOffsetTicks();
			}
		}

		s_LastSnapTicks = NowTicks;
	}

	void UpdatePingSample(int PingMs)
	{
		if(PingMs <= 0 || PingMs > 2000)
			return;
		// Deduplicate identical consecutive scoreboard values so motionless ping doesn't wipe real variance
		if(PingMs == s_LastPingSample && s_PingHistoryCount >= 4)
			return;

		s_LastPingSample = PingMs;

		if(s_PingHistoryCount == PING_FALLBACK_SIZE)
		{
			const int64_t oldPing = s_aPingHistory[s_PingHistoryIndex];
			s_PingSum -= oldPing;
			s_PingSqSum -= oldPing * oldPing;
		}
		else
		{
			s_PingHistoryCount++;
		}

		s_aPingHistory[s_PingHistoryIndex] = PingMs;
		s_PingHistoryIndex = (s_PingHistoryIndex + 1) % PING_FALLBACK_SIZE;

		const int64_t newPing = PingMs;
		s_PingSum += newPing;
		s_PingSqSum += newPing * newPing;

		s_TargetOffsetTicks = ComputeTargetOffsetTicks();
	}

	void AdvanceFrame(float FrameDeltaSeconds)
	{
		if(std::isnan(FrameDeltaSeconds) || std::isinf(FrameDeltaSeconds) || FrameDeltaSeconds <= 0.0f)
			return;

		const float dt = std::min(FrameDeltaSeconds, 0.1f);
		if(!s_OffsetInitialized)
		{
			s_SmoothedOffsetTicks = s_TargetOffsetTicks;
			s_OffsetInitialized = true;
			return;
		}

		// Frame-rate-independent exponential smoothing (tau = 250ms) + slew-rate limiter (0.08 ticks/sec)
		// Prevents abrupt integer CarryOverTicks jumps in AcInputs::ApplyOffset during gameplay.
		const float alpha = 1.0f - std::exp(-dt / 0.25f);
		const float desiredStep = (s_TargetOffsetTicks - s_SmoothedOffsetTicks) * alpha;
		const float maxStep = 0.08f * dt;
		s_SmoothedOffsetTicks += std::clamp(desiredStep, -maxStep, maxStep);
		s_SmoothedOffsetTicks = std::clamp(s_SmoothedOffsetTicks, 0.0f, 0.35f);
	}

	float GetAdaptiveLatencyOffset()
	{
		return s_OffsetInitialized ? s_SmoothedOffsetTicks : s_TargetOffsetTicks;
	}
}

// =========================================================================
// aX30 3.0 Engine (aXv3 - Strict O(1), Zero-Array EWMA, Harmonic PCHIP)
// =========================================================================
namespace aX30v3
{
	namespace
	{
		// RFC 6298 (Jacobson-Karels) scalar EWMA state: O(1), zero drift, L1-resident
		float s_SrttMs = 0.0f;
		float s_RttVarMs = 0.0f;
		float s_LatePressureEma = 0.0f;
		int s_TimingSamples = 0;

		// Snapshot arrival jitter EWMA (dummy-aware to avoid false spikes on dummy swap)
		float s_SnapJitterEmaMs = 0.0f;
		int s_SnapSamples = 0;
		int64_t s_LastSnapTicks = 0;
		int s_LastSnapDummy = -1;

		// Deduplicated ping fallback EWMA when NETMSG_INPUTTIMING is unavailable
		float s_PingMeanMs = 0.0f;
		float s_PingVarMs = 0.0f;
		int s_PingSamples = 0;
		int s_LastPingSample = -1;

		// Passive packet loss % signal (fed from O(1) client tracker, 0 extra network traffic)
		float s_PacketLossEma = 0.0f;

		// Separate local vs others adaptive targets & FPS-independent smoothers
		float s_TargetLocalTicks = 0.0f;
		float s_SmoothedLocalTicks = 0.0f;
		float s_TargetOthersTicks = 0.0f;
		float s_SmoothedOthersTicks = 0.0f;
		bool s_Initialized = false;

		float EvalHarmonicPchip1D(float p_prev, float p0, float p1, float p_next, float v0, float v1, bool has_vel, float t)
		{
			const float delta = p1 - p0;
			if(std::fabs(delta) < 1e-4f)
				return p0;

			const float d_prev = p0 - p_prev;
			const float d_next = p_next - p1;

			// Weighted harmonic mean (Fritsch-Butland / Steffen PCHIP):
			// C1-continuous across 0 (smooth starts/stops) and strictly zero at extrema/bounces.
			float m0 = 0.0f;
			if(d_prev * delta > 0.0f)
				m0 = (2.0f * d_prev * delta) / (d_prev + delta);

			float m1 = 0.0f;
			if(delta * d_next > 0.0f)
				m1 = (2.0f * delta * d_next) / (delta + d_next);

			// Blend CCharacterCore velocity only on non-extremum segments and clamp against VelocityRamp scaling
			if(has_vel && !std::isnan(v0) && !std::isinf(v0) && !std::isnan(v1) && !std::isinf(v1))
			{
				if(m0 != 0.0f && v0 * delta > 0.0f)
				{
					const float minBound = std::min(0.5f * m0, 1.5f * m0);
					const float maxBound = std::max(0.5f * m0, 1.5f * m0);
					const float v0Safe = std::clamp(v0, minBound, maxBound);
					m0 = 0.70f * m0 + 0.30f * v0Safe;
				}
				if(m1 != 0.0f && v1 * delta > 0.0f)
				{
					const float minBound = std::min(0.5f * m1, 1.5f * m1);
					const float maxBound = std::max(0.5f * m1, 1.5f * m1);
					const float v1Safe = std::clamp(v1, minBound, maxBound);
					m1 = 0.70f * m1 + 0.30f * v1Safe;
				}
			}

			// Enforce Fritsch-Carlson monotonicity (zero overshoot past [P0, P1])
			const float inv_delta = 1.0f / delta;
			const float alpha = m0 * inv_delta;
			const float beta = m1 * inv_delta;
			const float radius_sq = alpha * alpha + beta * beta;
			if(radius_sq > 9.0f)
			{
				const float tau = 3.0f / std::sqrt(radius_sq);
				m0 = tau * alpha * delta;
				m1 = tau * beta * delta;
			}

			// Cubic Hermite basis in Horner form
			const float c3 = 2.0f * (p0 - p1) + m0 + m1;
			const float c2 = 3.0f * (p1 - p0) - 2.0f * m0 - m1;
			const float c1 = m0;
			const float c0 = p0;
			return ((c3 * t + c2) * t + c1) * t + c0;
		}

		void RecomputeTargets()
		{
			const bool hasHighRes = s_TimingSamples >= 6;
			const bool hasSnap = s_SnapSamples >= 6;

			// Mild bounded bonus for real packet loss (0..20% -> 0..0.10 ticks)
			const float lossTicks = std::clamp(s_PacketLossEma * 0.005f, 0.0f, 0.10f);

			// Local player target: RTTVAR + snapshot jitter + tight input margin pressure + packet loss
			float localTarget = 0.0f;
			if(hasHighRes || hasSnap)
			{
				const float combinedJitterMs = hasHighRes ? (0.70f * s_RttVarMs + 0.30f * s_SnapJitterEmaMs) : s_SnapJitterEmaMs;
				const float jitterTicks = (combinedJitterMs / 20.0f) * 0.65f;
				const float marginTicks = hasHighRes ? (s_LatePressureEma * 0.18f) : 0.0f;
				localTarget = jitterTicks + marginTicks + lossTicks;
			}
			else if(s_PingSamples >= 4)
			{
				localTarget = (s_PingVarMs / 20.0f) * 0.65f + lossTicks;
			}
			s_TargetLocalTicks = (std::isnan(localTarget) || std::isinf(localTarget)) ? 0.0f : std::clamp(localTarget, 0.0f, 0.35f);

			// Other players target: ONLY snapshot arrival jitter + packet loss (not local input margin)
			float othersTarget = 0.0f;
			if(hasSnap)
			{
				othersTarget = (s_SnapJitterEmaMs / 20.0f) * 0.65f + lossTicks;
			}
			else if(s_PingSamples >= 4)
			{
				othersTarget = (s_PingVarMs / 20.0f) * 0.45f + lossTicks;
			}
			s_TargetOthersTicks = (std::isnan(othersTarget) || std::isinf(othersTarget)) ? 0.0f : std::clamp(othersTarget, 0.0f, 0.25f);
		}
	} // namespace

	void Reset()
	{
		s_SrttMs = 0.0f;
		s_RttVarMs = 0.0f;
		s_LatePressureEma = 0.0f;
		s_TimingSamples = 0;

		s_SnapJitterEmaMs = 0.0f;
		s_SnapSamples = 0;
		s_LastSnapTicks = 0;
		s_LastSnapDummy = -1;

		s_PingMeanMs = 0.0f;
		s_PingVarMs = 0.0f;
		s_PingSamples = 0;
		s_LastPingSample = -1;

		s_PacketLossEma = 0.0f;

		s_TargetLocalTicks = 0.0f;
		s_SmoothedLocalTicks = 0.0f;
		s_TargetOthersTicks = 0.0f;
		s_SmoothedOthersTicks = 0.0f;
		s_Initialized = false;
	}

	vec2 EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, vec2 Vel0, vec2 Vel1, bool HasVel, float Fraction)
	{
		if(std::isnan(Fraction) || std::isinf(Fraction) ||
		   std::isnan(P0.x) || std::isnan(P0.y) || std::isnan(P1.x) || std::isnan(P1.y))
			return P0;

		const float t = std::clamp(Fraction, 0.0f, 1.0f);

		const float segDist = distance(P0, P1);
		if(segDist > 320.0f)
			return P1; // Teleporter transition
		if(segDist > 256.0f)
			return mix(P0, P1, t);

		if(std::isnan(P_prev.x) || std::isnan(P_prev.y) || distance(P_prev, P0) > 256.0f)
			P_prev = P0;
		if(std::isnan(P_next.x) || std::isnan(P_next.y) || distance(P1, P_next) > 256.0f)
			P_next = P1;

		return vec2(
			EvalHarmonicPchip1D(P_prev.x, P0.x, P1.x, P_next.x, Vel0.x, Vel1.x, HasVel, t),
			EvalHarmonicPchip1D(P_prev.y, P0.y, P1.y, P_next.y, Vel0.y, Vel1.y, HasVel, t));
	}

	vec2 EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, float Fraction)
	{
		return EvaluateTrajectory(P_prev, P0, P1, P_next, vec2(0.0f, 0.0f), vec2(0.0f, 0.0f), false, Fraction);
	}

	void UpdateNetworkTiming(float RttMs, float InputMarginMs)
	{
		if(std::isnan(RttMs) || std::isinf(RttMs) || RttMs <= 0.0f || RttMs > 2000.0f)
			return;
		if(std::isnan(InputMarginMs) || std::isinf(InputMarginMs))
			InputMarginMs = 0.0f;

		if(s_TimingSamples == 0)
		{
			s_SrttMs = RttMs;
			s_RttVarMs = 0.0f;
		}
		else
		{
			const float rawDiff = RttMs - s_SrttMs;
			// Outlier clamp prevents single Wi-Fi spike from poisoning RTTVAR for seconds
			const float maxSpike = (s_TimingSamples >= 6) ? std::max(25.0f, 3.0f * s_RttVarMs) : 250.0f;
			const float clampedDiff = std::clamp(rawDiff, -maxSpike, maxSpike);
			s_RttVarMs = 0.875f * s_RttVarMs + 0.125f * std::fabs(clampedDiff);
			s_SrttMs += 0.125f * clampedDiff;
		}

		const float isTight = (InputMarginMs < 4.0f) ? 1.0f : 0.0f;
		s_LatePressureEma = (s_TimingSamples == 0) ? isTight : (0.9375f * s_LatePressureEma + 0.0625f * isTight);
		if(s_TimingSamples < 64)
			s_TimingSamples++;

		RecomputeTargets();
	}

	void UpdateSnapshotArrival(int64_t NowTicks, int64_t Freq, int TickDelta, int TickSpeed, int Dummy)
	{
		if(Freq <= 0 || TickSpeed <= 0 || NowTicks <= 0)
			return;

		// Reset timestamp reference on dummy switch so cross-dummy interval doesn't create a fake spike
		if(Dummy != s_LastSnapDummy)
		{
			s_LastSnapDummy = Dummy;
			s_LastSnapTicks = NowTicks;
			return;
		}

		if(s_LastSnapTicks > 0 && TickDelta > 0 && TickDelta <= 10)
		{
			const float dtMs = (float)((double)(NowTicks - s_LastSnapTicks) * 1000.0 / (double)Freq);
			const float expectedMs = (1000.0f * (float)TickDelta) / (float)TickSpeed;
			const float absJitterMs = std::fabs(dtMs - expectedMs);
			if(!std::isnan(absJitterMs) && !std::isinf(absJitterMs) && absJitterMs < 250.0f)
			{
				const float clampedJitter = (s_SnapSamples >= 6) ? std::min(absJitterMs, std::max(25.0f, 3.0f * s_SnapJitterEmaMs)) : std::min(absJitterMs, 120.0f);
				s_SnapJitterEmaMs = (s_SnapSamples == 0) ? clampedJitter : (0.875f * s_SnapJitterEmaMs + 0.125f * clampedJitter);
				if(s_SnapSamples < 64)
					s_SnapSamples++;
				RecomputeTargets();
			}
		}

		s_LastSnapTicks = NowTicks;
	}

	void UpdatePingSample(int PingMs)
	{
		if(PingMs <= 0 || PingMs > 2000)
			return;
		if(PingMs == s_LastPingSample && s_PingSamples >= 4)
			return;

		s_LastPingSample = PingMs;
		const float pingF = (float)PingMs;
		if(s_PingSamples == 0)
		{
			s_PingMeanMs = pingF;
			s_PingVarMs = 0.0f;
		}
		else
		{
			const float diff = std::clamp(pingF - s_PingMeanMs, -120.0f, 120.0f);
			s_PingVarMs = 0.85f * s_PingVarMs + 0.15f * std::fabs(diff);
			s_PingMeanMs += 0.15f * diff;
		}
		if(s_PingSamples < 32)
			s_PingSamples++;

		RecomputeTargets();
	}

	void UpdatePacketLoss(float LossPercent)
	{
		if(std::isnan(LossPercent) || std::isinf(LossPercent))
			return;
		const float clamped = std::clamp(LossPercent, 0.0f, 100.0f);
		s_PacketLossEma = 0.90f * s_PacketLossEma + 0.10f * clamped;
		RecomputeTargets();
	}

	void AdvanceFrame(float FrameDeltaSeconds)
	{
		if(std::isnan(FrameDeltaSeconds) || std::isinf(FrameDeltaSeconds) || FrameDeltaSeconds <= 0.0f)
			return;

		const float dt = std::min(FrameDeltaSeconds, 0.1f);
		if(!s_Initialized)
		{
			s_SmoothedLocalTicks = s_TargetLocalTicks;
			s_SmoothedOthersTicks = s_TargetOthersTicks;
			s_Initialized = true;
			return;
		}

		const float alpha = 1.0f - std::exp(-dt / 0.25f);
		const float maxStep = 0.08f * dt;

		const float localStep = (s_TargetLocalTicks - s_SmoothedLocalTicks) * alpha;
		s_SmoothedLocalTicks = std::clamp(s_SmoothedLocalTicks + std::clamp(localStep, -maxStep, maxStep), 0.0f, 0.35f);

		const float othersStep = (s_TargetOthersTicks - s_SmoothedOthersTicks) * alpha;
		s_SmoothedOthersTicks = std::clamp(s_SmoothedOthersTicks + std::clamp(othersStep, -maxStep, maxStep), 0.0f, 0.25f);
	}

	float GetAdaptiveLatencyOffset(bool ForOthers)
	{
		if(ForOthers)
			return s_Initialized ? s_SmoothedOthersTicks : s_TargetOthersTicks;
		return s_Initialized ? s_SmoothedLocalTicks : s_TargetLocalTicks;
	}
}