# Touch test vectors

Each CSV file is one run of the logic layer in `touch.c`, written by hand from the rules in
[touch-input.md](../../doc/plans/touch-input.md), section 5. The test build sets the
calibration so that raw = screen pixel. Each file starts from a clean state. One row per step,
and the first field says which:

    s,ms,contact,x,y          one controller sample (touch_step)
    u,down,pressed,released,x,y,dx,dy,start_x,start_y,hold_ms,gesture
                              touch_update(), then the snapshot must match
    p,gesture,x,y,start_x,start_y,duration_ms
                              touch_poll() must return this event
    p,none                    touch_poll() must return nothing
    f                         touch_flush()
    d,count                   touch_dropped() must equal count

`gesture` is one of `none tap long left right up down`. Booleans are 0 or 1. Lines starting
with `#` are comments. Samples are 10 ms apart, as the sampler runs, and a touch needs two
samples in a row to start or end.

Example: a tap that fits between two updates. The finger goes down at 100 ms, the press is
accepted at 110, and the release at 200 and 210 backdates to 200.

    s,100,1,160,120
    s,110,1,160,120
    s,200,0,0,0
    s,210,0,0,0
    u,0,1,1,160,120,0,0,160,120,0,tap
