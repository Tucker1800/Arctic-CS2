# CS2 Rush mode radar reference

Saved for a future radar update. The [forum post by Elfy](https://www.unknowncheats.me/forum/4808169-post1.html) reports that Rush uses one map with 20 rooms. Players teleport between rooms each round while the map name stays the same.

Use the local player's world position to identify the current room and switch radar images when the room changes. Show the full-map image when the player is outside the known rooms. The coordinates below are the image's upper-left world position, and scale is world units per pixel. Verify the transforms against the game assets when implementing the update.

| Image | X | Y | Scale |
| --- | ---: | ---: | ---: |
| room101 | 1376 | 3520 | 1.781250 |
| room102 | 1263 | -841 | 1.974121 |
| room103 | 1263 | -3837 | 2.369141 |
| room104 | 1744 | 7836 | 2.484375 |
| room201 | -1748 | -3808 | 2.156250 |
| room202 | -4656 | -3968 | 1.593750 |
| room203 | -9400 | 3879 | 2.647462 |
| room204 | -10880 | -3136 | 2.906250 |
| room205 | -2336 | -304 | 2.375000 |
| room206 | -6008 | 8 | 2.906250 |
| room207 | -10560 | -224 | 3.156250 |
| room208 | -2464 | 3604 | 2.453125 |
| room209 | -5504 | 3296 | 1.593750 |
| room210 | -10088 | 7424 | 3.859375 |
| room211 | -3104 | 7088 | 2.406250 |
| room212 | -6176 | 7596 | 2.297851 |
| room301 | 4608 | 5696 | 2.593750 |
| room401 | 4544 | -528 | 2.500000 |
| roomparty | 454 | 1184 | 1.585938 |
| convoy | -6720 | -5952 | 4.562499 |
| Full-map fallback | -11240 | 9944 | 18.910156 |

The source identifies `convoy` as the intro cinematic room. Use the radar image dimensions with each transform to determine the room bounds.
