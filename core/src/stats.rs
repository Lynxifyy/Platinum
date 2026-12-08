//! Frame-time statistics: a fixed ring, no allocation on the per-frame path.

pub const WINDOW: usize = 240;

#[derive(Clone)]
pub struct FrameStats {
    intervals: [i64; WINDOW],
    next: usize,
    count: usize,
    total_frames: u64,
    last_us: i64,
}

impl Default for FrameStats {
    fn default() -> Self {
        Self::new()
    }
}

impl FrameStats {
    pub fn new() -> Self {
        Self {
            intervals: [0; WINDOW],
            next: 0,
            count: 0,
            total_frames: 0,
            last_us: 0,
        }
    }

    pub fn push(&mut self, dt_us: i64) {
        if dt_us <= 0 {
            return;
        }
        // A gap of more than ten seconds is a pause, not a frame: letting it into the window would
        // poison the lows for minutes.
        if dt_us > 10_000_000 {
            self.total_frames = self.total_frames.saturating_add(1);
            return;
        }
        self.last_us = dt_us;
        self.intervals[self.next] = dt_us;
        self.next = (self.next + 1) % WINDOW;
        self.count = (self.count + 1).min(WINDOW);
        self.total_frames = self.total_frames.saturating_add(1);
    }

    pub fn reset(&mut self) {
        *self = Self::new();
    }

    /// The most recent interval in microseconds.
    pub fn last_us(&self) -> i64 {
        self.last_us
    }

    pub fn samples(&self) -> usize {
        self.count
    }

    pub fn total_frames(&self) -> u64 {
        self.total_frames
    }

    pub fn average_us(&self) -> f64 {
        if self.count == 0 {
            return 0.0;
        }
        let sum: i64 = self.intervals[..self.count].iter().sum();
        sum as f64 / self.count as f64
    }

    pub fn fps(&self) -> f64 {
        let avg = self.average_us();
        if avg <= 0.0 {
            0.0
        } else {
            1_000_000.0 / avg
        }
    }

    pub fn min_us(&self) -> i64 {
        self.intervals[..self.count].iter().copied().min().unwrap_or(0)
    }

    pub fn max_us(&self) -> i64 {
        self.intervals[..self.count].iter().copied().max().unwrap_or(0)
    }

    /// FPS of the 99th-percentile interval (the "1% low").
    pub fn low1_fps(&self) -> f64 {
        self.percentile_fps(0.99)
    }

    /// FPS of the worst interval in the window (the "0.1% low").
    pub fn low01_fps(&self) -> f64 {
        if self.count == 0 {
            return 0.0;
        }
        let worst = self.max_us();
        if worst <= 0 {
            0.0
        } else {
            1_000_000.0 / worst as f64
        }
    }

    fn percentile_fps(&self, q: f64) -> f64 {
        if self.count == 0 {
            return 0.0;
        }
        let mut scratch = [0i64; WINDOW];
        scratch[..self.count].copy_from_slice(&self.intervals[..self.count]);
        let slice = &mut scratch[..self.count];
        slice.sort_unstable();
        let idx = ((slice.len() - 1) as f64 * q).round() as usize;
        let us = slice[idx.min(slice.len() - 1)];
        if us <= 0 {
            0.0
        } else {
            1_000_000.0 / us as f64
        }
    }

    /// `(p50, p95, p99)` intervals in microseconds.
    pub fn percentiles(&self) -> (i64, i64, i64) {
        if self.count == 0 {
            return (0, 0, 0);
        }
        let mut scratch = [0i64; WINDOW];
        scratch[..self.count].copy_from_slice(&self.intervals[..self.count]);
        let slice = &mut scratch[..self.count];
        slice.sort_unstable();
        let at = |q: f64| {
            let idx = ((slice.len() - 1) as f64 * q).round() as usize;
            slice[idx.min(slice.len() - 1)]
        };
        (at(0.50), at(0.95), at(0.99))
    }

    /// Standard deviation of the interval, in microseconds.
    pub fn jitter_us(&self) -> f64 {
        if self.count < 2 {
            return 0.0;
        }
        let mean = self.average_us();
        let var: f64 = self.intervals[..self.count]
            .iter()
            .map(|v| {
                let d = *v as f64 - mean;
                d * d
            })
            .sum::<f64>()
            / self.count as f64;
        var.sqrt()
    }

    /// Intervals above twice the median, scaled to a per-minute rate.
    pub fn hitches_per_minute(&self) -> i32 {
        if self.count < 8 {
            return 0;
        }
        let (p50, _, _) = self.percentiles();
        if p50 <= 0 {
            return 0;
        }
        let threshold = p50 * 2;
        let hitches = self.intervals[..self.count]
            .iter()
            .filter(|v| **v > threshold)
            .count();
        let seconds = self.average_us() * self.count as f64 / 1_000_000.0;
        if seconds <= 0.0 {
            0
        } else {
            (hitches as f64 / seconds * 60.0).round() as i32
        }
    }

    /// A snapshot of the last `n` intervals, oldest first, for the graph.
    pub fn recent(&self, n: usize, out: &mut [i64]) -> usize {
        let n = n.min(out.len()).min(self.count);
        if n == 0 {
            return 0;
        }
        let start = (self.next + WINDOW - n) % WINDOW;
        for i in 0..n {
            out[i] = self.intervals[(start + i) % WINDOW];
        }
        n
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn feed(stats: &mut FrameStats, us: &[i64]) {
        for v in us {
            stats.push(*v);
        }
    }

    #[test]
    fn empty_stats_report_zero() {
        let stats = FrameStats::new();
        assert_eq!(stats.samples(), 0);
        assert_eq!(stats.fps(), 0.0);
        assert_eq!(stats.low1_fps(), 0.0);
        assert_eq!(stats.jitter_us(), 0.0);
        assert_eq!(stats.hitches_per_minute(), 0);
    }

    #[test]
    fn a_steady_sixty_reports_sixty() {
        let mut stats = FrameStats::new();
        feed(&mut stats, &[16_667; 120]);
        assert!((stats.fps() - 60.0).abs() < 0.05);
        assert!((stats.low1_fps() - 60.0).abs() < 0.05);
        assert!(stats.jitter_us() < 1.0);
    }

    #[test]
    fn one_worst_frame_lowers_the_point_one_low() {
        let mut stats = FrameStats::new();
        let mut data = [16_667i64; 200];
        data[100] = 100_000;
        feed(&mut stats, &data);
        assert!((stats.low01_fps() - 10.0).abs() < 0.01);
        assert!(stats.low1_fps() > 55.0);
    }

    #[test]
    fn the_window_ages_out_old_frames() {
        let mut stats = FrameStats::new();
        feed(&mut stats, &[100_000; WINDOW]);
        feed(&mut stats, &[16_667; WINDOW]);
        assert!((stats.fps() - 60.0).abs() < 0.05);
        assert_eq!(stats.samples(), WINDOW);
    }

    #[test]
    fn the_last_interval_is_the_newest_one() {
        let mut stats = FrameStats::new();
        feed(&mut stats, &[16_667, 20_000, 33_000]);
        assert_eq!(stats.last_us(), 33_000);
    }

    #[test]
    fn a_long_pause_is_not_a_frame() {
        let mut stats = FrameStats::new();
        feed(&mut stats, &[16_667, 30_000_000, 16_667]);
        assert_eq!(stats.samples(), 2);
        assert_eq!(stats.total_frames(), 3);
    }

    #[test]
    fn recent_returns_oldest_first() {
        let mut stats = FrameStats::new();
        feed(&mut stats, &[1, 2, 3, 4, 5]);
        let mut out = [0i64; 3];
        let n = stats.recent(3, &mut out);
        assert_eq!(n, 3);
        assert_eq!(out, [3, 4, 5]);
    }

    #[test]
    fn hitches_are_counted_against_the_median() {
        let mut stats = FrameStats::new();
        let mut data = [16_667i64; 120];
        data[10] = 60_000;
        data[20] = 60_000;
        feed(&mut stats, &data);
        let hitches = stats.hitches_per_minute();
        assert!(hitches > 0, "hitches {hitches}");
    }

    #[test]
    fn percentiles_are_ordered() {
        let mut stats = FrameStats::new();
        let mut data = [16_667i64; 100];
        data[0] = 1;
        data[99] = 1_000_000;
        feed(&mut stats, &data);
        let (p50, p95, p99) = stats.percentiles();
        assert!(p50 <= p95 && p95 <= p99);
    }
}
