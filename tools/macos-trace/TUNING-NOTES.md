# Tuning notes (Apple M4, background login session, 2026-12-26)

Method: a moving test page streamed to a headless Moonlight client over Tailscale, `LUMAX_TRACE` on.

## Result
The VideoToolbox timeline multiplier is now 8 (was 2). Median encode time, HEVC, 60 fps, same received bitrate:

| Resolution | 2x | 8x |
|---|---|---|
| 1920x1080 | 13.5 ms | 5.8 ms |
| 2560x1440 | 14.1 ms | 8.7 ms |
| 3840x2160 | 15.6 ms | 14.3 ms |
| 4480x2520 | not compared | 19.4 ms |

Absolute times drift: the 2x default measured 6 ms at 1080p early in the night and 13.5 ms later,
in three repeated runs. The comparison above is from the later, stable period.

## Switches (environment, read at launch)
`LUMAX_VT_RATEMULT` (1-8), `LUMAX_VT_LOWLAT`, `LUMAX_VT_INFLIGHT`, `LUMAX_VT_SPEED=1`, `LUMAX_VT_POWER=0`.

- LOWLAT=1: good up to 1440p (7.4 / 11.3 ms), but 45 fps and 44 ms at 4K.
- INFLIGHT=1 and RATEMULT=1: much worse at 1440p or 4K.
- SPEED, POWER: no useful gain on top of 8x.

## Other limits
- H.264 is slower than HEVC (9.3 vs 5.8 ms at 1080p), takes 49 ms at 4K and does not go above 4096 wide.
- The session's screen refreshes at 60 Hz, so 120 fps streams carry 60.
- macOS will not activate a virtual display off the console.
- Occasional large frames take 8-12 ms to send and the next frame queues behind them.
- Not measured: picture quality, client decode and display.
