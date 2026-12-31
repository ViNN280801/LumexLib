# unicode | Clang 23.1.7 Release | Windows 10.0.19044 AMD64

Medians. A ratio above 1 means Lumex took less time. See the module guide for the byte count.

| Case | Unit | Lumex | Reference | Time | Reference / Lumex | Lumex bytes | Reference bytes |
| --- | --- | ---: | --- | ---: | ---: | ---: | ---: |
| to_wide short mixed | ns/call | 44.33 | Win32 | 72.59 | 1.637 | 32 | 32 |
| to_utf8 short mixed | ns/call | 46.62 | Win32 | 68.45 | 1.468 | 32 | 32 |
| to_wide ASCII | ns/call | 865.62 | Win32 | 960.11 | 1.109 | 8208 | 8208 |
| to_utf8 ASCII | ns/call | 3776.56 | Win32 | 839.21 | 0.222 | 4112 | 4112 |
| to_wide mixed | ns/call | 2543.99 | Win32 | 3227.10 | 1.269 | 5648 | 5648 |
| to_utf8 mixed | ns/call | 3119.09 | Win32 | 3774.51 | 1.210 | 4112 | 4112 |
| compile_time | ms/build | 315.15 | Win32 | 464.45 | 1.474 | - | - |
