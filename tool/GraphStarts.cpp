#include "GraphStarts.h"

namespace mkfx::tool {

const std::vector<GraphStart>& graphStarts() {
    static const std::vector<GraphStart> list = {
        {"Spiral", "Particles circle upward around the middle of the effect",
         "node 1 step 33 0\nnode 2 axis 0 0\nset 2 center 0 0 0\nnode 3 formula 13 0\nset 3 text a * 4 + b * (1 - c) * 3 + vec(0, 1.2, 0)\nlink 2.around 3.a\nlink 2.outward 3.b\nlink 2.distance 3.c\nlink 3.result 1.velocity\n"
         "node 4 note 0 20\nset 4 text a: around the axis, 4 m/s\\nb: back to 1 m from it\\nvec: upward\n"},
        {"Smoke eddies", "A force that swirls like smoke and grows while a particle lives",
         "node 1 step 33 0\nnode 2 swirl 15 0\nset 2 size 0.8\nset 2 drift 0.4\nnode 3 curve 0 6\nset 3 curve 0 0, 1 6\nlink 3.value 2.strength\nlink 2.vector 1.force\n"},
        {"Grid", "Particles are born in rows, by their number, and stand still",
         "node 1 birth 33 0\nnode 2 number 0 0\nnode 3 formula 13 0\nset 3 text vec(a % 8 - 3.5, 0.1, floor(a / 8) % 8 - 3.5) * 0.4\nlink 2.number 3.a\nlink 3.result 1.position\nnode 4 vector 13 10\nset 4 value 0 0 0\nlink 4.vector 1.velocity\n"},
        {"Along a path", "Each particle follows a figure eight, one behind the other",
         "node 1 step 45 0\nnode 2 age 0 0\nnode 3 random 0 10\nnode 4 add 13 0\nlink 2.life 4.a\nlink 3.value 4.b\nnode 5 sine 25 0\nlink 4.result 5.x\nnode 6 formula 30 12\nset 6 text vec(a * 1.5, 1 + a * b * 1.5, 0)\nlink 5.sine 6.a\nlink 5.cosine 6.b\nlink 6.result 1.position\n"},
        {"Gather, then burst", "A point pulls particles in, and halfway through their life pushes them away",
         "node 1 step 33 0\nnode 2 pull 15 0\nset 2 to 0 1 0\nnode 3 curve 0 4\nset 3 curve 0 12, 0.5 12 hold, 0.51 -40, 0.6 0\nlink 3.value 2.strength\nlink 2.force 1.force\n"},
        {"Flicker", "Every particle glimmers in a rhythm of its own",
         "node 1 look 36 0\nnode 2 settings 0 0\nnode 3 random 0 10\nnode 4 age 0 19\nnode 5 formula 16 6\nset 5 text a * (0.6 + 0.4 * sin(b * 12 + c * 40))\nlink 2.alpha 5.a\nlink 4.seconds 5.b\nlink 3.value 5.c\nlink 5.result 1.alpha\n"},
        {"Color by speed", "Fast particles are hot, slow ones are cool",
         "node 1 look 46 0\nnode 2 velocity 0 0\nnode 3 remap 12 0\nset 3 fromHigh 5\nlink 2.speed 3.x\nnode 4 gradient 28 0\nset 4 gradient 0 #3050FF, 0.5 #FF6020, 1 #FFF0C0\nlink 3.result 4.x\nlink 4.color 1.color\n"},
        {"Gone at the floor", "A particle that gets below the effect is gone",
         "node 1 step 33 0\nnode 2 position 0 0\nnode 3 split 11 0\nlink 2.position 3.vector\nnode 4 if 20 0\nset 4 a 0\nset 4 above 1 1 1\nlink 3.y 4.b\nlink 4.result 1.kill\n"},
    };
    return list;
}

} // namespace mkfx::tool
