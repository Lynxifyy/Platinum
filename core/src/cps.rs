//! Attack-rate scheduling for the CPS cap, the CPS boost and hold-to-attack.
//!
//! The input hooks run on the thread that delivers touch/key events, so the state here is a plain
//! struct owned by the hook. It is deliberately time-driven: every decision takes `now_us`, which
//! makes the behaviour testable with a synthetic clock instead of a device.

/// Rate limiter for inbound attack inputs.
#[derive(Clone, Copy, Debug)]
pub struct RateLimiter {
    cap: f32,
    last_us: i64,
}

impl RateLimiter {
    pub fn new(cap: f32) -> Self {
        Self {
            cap: cap.clamp(1.0, 60.0),
            last_us: i64::MIN / 2,
        }
    }

    pub fn set_cap(&mut self, cap: f32) {
        self.cap = cap.clamp(1.0, 60.0);
    }

    pub fn cap(&self) -> f32 {
        self.cap
    }

    /// True when this input may pass. A pass consumes a slot.
    pub fn allow(&mut self, now_us: i64) -> bool {
        let interval = (1_000_000.0 / self.cap as f64).round() as i64;
        if now_us.saturating_sub(self.last_us) < interval {
            return false;
        }
        self.last_us = now_us;
        true
    }

    pub fn reset(&mut self) {
        self.last_us = i64::MIN / 2;
    }
}

/// Deterministic jitter source. A fixed seed keeps the tests reproducible; the C++ side reseeds
/// from the clock at enable time.
#[derive(Clone, Copy, Debug)]
pub struct Jitter {
    state: u32,
}

impl Jitter {
    pub fn new(seed: u32) -> Self {
        Self {
            state: if seed == 0 { 0x9E37_79B9 } else { seed },
        }
    }

    /// A value in `[0, 1)`.
    pub fn next01(&mut self) -> f32 {
        // xorshift32
        let mut x = self.state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        self.state = x;
        (x >> 8) as f32 / 16_777_216.0
    }
}

/// Emits synthetic attack presses at a target rate, with optional human-like jitter.
#[derive(Clone, Copy, Debug)]
pub struct Burst {
    target: f32,
    jitter: f32,
    jitter_source: Jitter,
    next_us: i64,
    active: bool,
}

impl Burst {
    pub fn new(target: f32, jitter: f32, seed: u32) -> Self {
        Self {
            target: target.clamp(1.0, 60.0),
            jitter: jitter.clamp(0.0, 1.0),
            jitter_source: Jitter::new(seed),
            next_us: 0,
            active: false,
        }
    }

    pub fn set_target(&mut self, target: f32) {
        self.target = target.clamp(1.0, 60.0);
    }

    pub fn set_jitter(&mut self, jitter: f32) {
        self.jitter = jitter.clamp(0.0, 1.0);
    }

    pub fn target(&self) -> f32 {
        self.target
    }

    /// Starts emitting from `now_us`. Re-arming while active keeps the current schedule.
    pub fn start(&mut self, now_us: i64) {
        if !self.active {
            self.active = true;
            self.next_us = now_us;
        }
    }

    pub fn stop(&mut self) {
        self.active = false;
    }

    pub fn is_active(&self) -> bool {
        self.active
    }

    /// How many presses are due at `now_us`. Advances the schedule so a late call catches up, but
    /// never returns more than 4 at once: a stalled thread must not fire a burst into the server.
    pub fn due(&mut self, now_us: i64) -> u32 {
        if !self.active {
            return 0;
        }
        if now_us < self.next_us {
            return 0;
        }
        let base_interval = 1_000_000.0 / self.target as f64;
        let mut count = 0u32;
        while self.next_us <= now_us && count < 4 {
            count += 1;
            let spread = base_interval * self.jitter as f64;
            let offset = if spread > 0.0 {
                let r = self.jitter_source.next01() as f64;
                (r - 0.5) * spread
            } else {
                0.0
            };
            let step = (base_interval + offset).max(1.0);
            self.next_us += step.round() as i64;
        }
        if count == 4 {
            // Resynchronise after a stall instead of emitting an unbounded backlog.
            self.next_us = now_us + base_interval.round() as i64;
        }
        count
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_limiter_drops_inputs_above_the_cap() {
        let mut limiter = RateLimiter::new(10.0); // one per 100 ms
        assert!(limiter.allow(0));
        assert!(!limiter.allow(50_000));
        assert!(limiter.allow(100_000));
        assert!(!limiter.allow(150_000));
        assert!(limiter.allow(200_000));
    }

    #[test]
    fn the_limiter_tolerates_a_slow_stream() {
        let mut limiter = RateLimiter::new(12.0);
        for i in 0..10 {
            assert!(limiter.allow(i * 200_000));
        }
    }

    #[test]
    fn jitter_is_deterministic_for_a_seed() {
        let mut a = Jitter::new(7);
        let mut b = Jitter::new(7);
        for _ in 0..16 {
            assert_eq!(a.next01(), b.next01());
        }
    }

    #[test]
    fn jitter_stays_in_range() {
        let mut j = Jitter::new(1);
        for _ in 0..1000 {
            let v = j.next01();
            assert!((0.0..1.0).contains(&v));
        }
    }

    #[test]
    fn a_burst_emits_at_its_target_rate() {
        let mut burst = Burst::new(10.0, 0.0, 1);
        burst.start(0);
        assert_eq!(burst.due(0), 1);
        assert_eq!(burst.due(50_000), 0);
        assert_eq!(burst.due(100_000), 1);
        assert_eq!(burst.due(100_001), 0);
        assert_eq!(burst.due(200_000), 1);
    }

    #[test]
    fn a_stalled_burst_does_not_fire_a_backlog() {
        let mut burst = Burst::new(20.0, 0.0, 1);
        burst.start(0);
        let fired = burst.due(10_000_000);
        assert!(fired <= 4, "fired {fired}");
        // The schedule resynchronised, so the next press is one interval away.
        assert_eq!(burst.due(10_000_001), 0);
        assert_eq!(burst.due(10_050_000), 1);
    }

    #[test]
    fn a_stopped_burst_is_silent_and_restarts() {
        let mut burst = Burst::new(10.0, 0.0, 1);
        burst.start(0);
        assert_eq!(burst.due(0), 1);
        burst.stop();
        assert_eq!(burst.due(1_000_000), 0);
        burst.start(2_000_000);
        assert_eq!(burst.due(2_000_000), 1);
    }

    #[test]
    fn jitter_keeps_the_average_close_to_the_target() {
        let mut burst = Burst::new(20.0, 0.5, 99);
        burst.start(0);
        let mut fired = 0;
        let mut t = 0i64;
        while t < 1_000_000 {
            fired += burst.due(t);
            t += 1_000;
        }
        // 20 CPS over one second: the cap of four per call plus jitter can only reduce this
        // slightly, never inflate it.
        assert!((15..=21).contains(&fired), "fired {fired}");
    }
}
