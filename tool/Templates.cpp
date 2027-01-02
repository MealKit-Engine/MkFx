#include "Templates.h"

#include "Strings.h"

namespace mkfx::tool {

const std::vector<TemplateText>& templateTexts() {
    static const std::vector<TemplateText> list = {
        {"muzzle", trn("Muzzle flash"), R"(@format effect 2
emitter flash
  count 2
  lifetime 0.07
  radius 0.02
  speed 0
  gravity 0
  texture textures/mkfx/flare.png
  size 0 0.7, 1 0.25
  color 0 #FFF2C0, 1 #FF902000
  light 2
  lightRange 5
emitter sparks
  count 14
  lifetime 0.18
  lifetimeRandom 0.5
  shape cone
  radius 0.03
  direction 1 0 0
  spread 0.25
  speed 12
  speedRandom 0.6
  gravity 3
  draw stretched
  stretch 0.02
  texture textures/mkfx/spark.png
  size 0.07
  color 0 #FFE9A0, 1 #FF700000
emitter smoke
  count 6
  lifetime 0.6
  shape cone
  radius 0.03
  direction 1 0 0
  spread 0.3
  speed 2
  gravity -0.5
  drag 4
  texture textures/mkfx/smoke.png
  blend alpha
  size 0 0.1, 1 0.5 out
  color 0 #90909060, 1 #90909000
)"},
        {"impact", trn("Hit impact"), R"(@format effect 2
emitter flash
  count 1
  lifetime 0.12
  lifetimeRandom 0
  radius 0
  speed 0
  gravity 0
  texture textures/mkfx/star.png
  size 0 1.1, 1 0.2 out
  color 0 #FFFFFF, 1 #FFD06000
  light 1.5
  lightRange 4
emitter ring
  count 1
  lifetime 0.28
  lifetimeRandom 0
  radius 0
  speed 0
  gravity 0
  offset 0 0.6 0
  texture textures/mkfx/ring.png
  size 0 0.2, 1 1.6 out
  color 0 #FFFFFFC0, 1 #FFFFFF00
emitter sparks
  count 22
  lifetime 0.35
  lifetimeRandom 0.5
  radius 0.05
  spread 1
  speed 7
  speedRandom 0.6
  gravity 8
  drag 3
  draw stretched
  stretch 0.03
  texture textures/mkfx/spark.png
  size 0 0.09, 1 0.03
  color 0 #FFF0C0, 1 #FF601000
)"},
        {"fireball", trn("Fireball"), R"(@format effect 2
emitter smoke
  count 14
  delay 0.12
  lifetime 1.6
  lifetimeRandom 0.3
  radius 0.5
  spread 1
  speed 2
  gravity -0.8
  drag 2
  texture textures/mkfx/smoke_sheet.png
  columns 4
  rows 4
  frameBlend yes
  blend alpha
  size 0 0.8, 1 1.9 out
  color 0 #30303000, 0.15 #303030B0, 1 #50505000
emitter fire
  count 22
  lifetime 0.7
  lifetimeRandom 0.3
  radius 0.35
  spread 1
  speed 5
  drag 6
  gravity -0.6
  texture textures/mkfx/fire_sheet.png
  columns 4
  rows 4
  frameBlend yes
  size 0 0.5, 1 1.6 out
  color 0 #FFF0C0, 0.4 #FF8020, 1 #80100000
  light 2
  lightRange 7
emitter embers
  count 30
  lifetime 1.2
  lifetimeRandom 0.6
  radius 0.2
  spread 1
  speed 8
  speedRandom 0.7
  gravity 6
  drag 1
  collide floor
  floor -0.6
  bounce 0.3
  texture textures/mkfx/glow.png
  size 0 0.12, 1 0.02
  color 0 #FFD080, 1 #FF400000
)"},
        {"campfire", trn("Campfire"), R"(@format effect 2
emitter smoke
  count 0
  rate 6
  duration 1
  loop yes
  prewarm 2
  lifetime 2.6
  shape cone
  radius 0.2
  spread 0.15
  speed 0.8
  gravity -0.5
  drag 0.6
  noise 1.5
  texture textures/mkfx/smoke.png
  blend alpha
  size 0 0.3, 1 1.1
  color 0 #50505000, 0.3 #50505050, 1 #60606000
emitter flames
  count 0
  rate 26
  duration 1
  loop yes
  prewarm 1
  lifetime 0.7
  lifetimeRandom 0.3
  shape cone
  radius 0.22
  spread 0.15
  speed 0.9
  gravity -1.5
  texture textures/mkfx/flame.png
  upright yes
  size 0 0.45, 0.5 0.4, 1 0.1
  color 0 #FFD880, 0.45 #FF7010C0, 1 #90100000
  light 0.6
  lightRange 5
emitter embers
  count 0
  rate 10
  duration 1
  loop yes
  lifetime 1.5
  lifetimeRandom 0.5
  radius 0.2
  spread 0.35
  speed 1.6
  gravity -0.6
  noise 4
  noiseSize 0.5
  texture textures/mkfx/glow.png
  size 0 0.06, 1 0.01
  color 0 #FFC060, 1 #FF400000
)"},
        {"torch", trn("Torch"), R"(@format effect 2
emitter glow
  count 0
  rate 8
  duration 1
  loop yes
  prewarm 1
  lifetime 0.5
  radius 0.02
  speed 0
  gravity 0
  texture textures/mkfx/soft.png
  size 0.8
  color 0 #FF801000, 0.5 #FF801030, 1 #FF801000
  light 0.8
  lightRange 6
emitter flame
  count 0
  rate 30
  duration 1
  loop yes
  prewarm 1
  lifetime 0.45
  lifetimeRandom 0.3
  radius 0.05
  spread 0.1
  speed 0.9
  speedRandom 0.3
  gravity -2
  texture textures/mkfx/flame.png
  upright yes
  size 0 0.3, 1 0.06
  color 0 #FFE0A0, 0.4 #FF8018C0, 1 #A0180000
)"},
        {"column", trn("Smoke column"), R"(@format effect 2
emitter smoke
  count 0
  rate 9
  duration 1
  loop yes
  prewarm 4
  lifetime 4
  lifetimeRandom 0.3
  shape cone
  radius 0.3
  spread 0.1
  speed 1.4
  gravity -0.25
  drag 0.3
  noise 0.8
  noiseSize 2
  texture textures/mkfx/smoke_sheet.png
  columns 4
  rows 4
  frameBlend yes
  blend alpha
  lit yes
  softDepth 0.5
  size 0 0.6, 1 2.4
  color 0 #A0A0A000, 0.15 #A0A0A0A0, 1 #C0C0C000
)"},
        {"steam", trn("Steam vent"), R"(@format effect 2
emitter steam
  count 0
  rate 30
  duration 1
  loop yes
  lifetime 1
  lifetimeRandom 0.3
  shape cone
  radius 0.08
  spread 0.15
  speed 4
  speedRandom 0.3
  drag 2.5
  gravity -1
  texture textures/mkfx/smoke.png
  blend alpha
  size 0 0.1, 1 0.9 out
  color 0 #F0F4FF00, 0.15 #F0F4FF70, 1 #F0F4FF00
)"},
        {"fountain", trn("Fountain"), R"(@format effect 2
emitter water
  count 0
  rate 120
  duration 1
  loop yes
  prewarm 1.5
  lifetime 1.4
  shape cone
  radius 0.05
  spread 0.12
  speed 6
  speedRandom 0.15
  gravity 9.8
  collide floor
  bounce 0.15
  hitLoss 0.6
  draw stretched
  stretch 0.02
  texture textures/mkfx/drop.png
  blend alpha
  size 0.08
  color 0 #D0ECFFE0, 1 #90C8F000
)"},
        {"rain", trn("Rain"), R"(@format effect 2
reach 30 45
emitter drops
  count 0
  rate 400
  duration 1
  loop yes
  prewarm 1
  lifetime 0.6
  lifetimeRandom 0.1
  shape box
  shapeSize 10 0.2 10
  offset 0 6 0
  direction 0 -1 0
  spread 0
  speed 11
  speedRandom 0.15
  gravity 2
  drag 0
  draw stretched
  stretch 0.03
  texture textures/mkfx/spark.png
  blend alpha
  size 0.03
  color 0 #C8D8F090, 1 #C8D8F060
)"},
        {"snow", trn("Snow"), R"(@format effect 2
reach 30 45
emitter flakes
  count 0
  rate 90
  duration 1
  loop yes
  prewarm 6
  lifetime 6
  lifetimeRandom 0.2
  shape box
  shapeSize 10 0.2 10
  offset 0 4 0
  direction 0 -1 0
  spread 0.2
  speed 0.7
  speedRandom 0.4
  gravity 0
  drag 0
  noise 0.7
  noiseSize 1.2
  texture textures/mkfx/snow.png
  blend alpha
  spin 0.2
  size 0.04 | 0.09
  color 0 #FFFFFF, 0.85 #FFFFFF, 1 #FFFFFF00
)"},
        {"confetti", trn("Confetti"), R"(@format effect 2
param tint #FFFFFF
emitter paper
  count 120
  lifetime 2.6
  lifetimeRandom 0.3
  radius 0.1
  spread 0.55
  speed 8
  speedRandom 0.6
  gravity 5
  drag 2.2
  noise 2
  texture textures/mkfx/square.png
  blend alpha
  spin 1.5
  size 0.09
  color 0 #FF4060, 1 #FF406000 | 0 #30C0FF, 1 #30C0FF00 * tint
)"},
        {"heal", trn("Heal"), R"(@format effect 2
emitter ring
  count 1
  lifetime 0.6
  lifetimeRandom 0
  radius 0
  speed 0
  gravity 0
  texture textures/mkfx/ring.png
  facing flat
  offset 0 0.03 0
  size 0 0.3, 1 1.8 out
  color 0 #80FFA0B0, 1 #80FFA000
  light 1
  lightRange 4
emitter stars
  count 0
  rate 30
  duration 0.8
  lifetime 0.9
  lifetimeRandom 0.3
  shape ring
  radius 0.6
  spread 0
  speed 1.4
  speedRandom 0.4
  gravity -0.5
  vortex 3
  drag 0.5
  texture textures/mkfx/star.png
  size 0 0, 0.2 0.22, 1 0
  color 0 #C0FFD0, 1 #30E06000
)"},
        {"levelup", trn("Level up"), R"(@format effect 2
emitter beam
  count 26
  lifetime 0.9
  lifetimeRandom 0.4
  shape ring
  radius 0.5
  spread 0
  speed 4
  speedRandom 0.6
  gravity 0
  drag 2
  draw stretched
  stretch 0.12
  texture textures/mkfx/spark.png
  size 0 0.12, 1 0.03
  color 0 #FFF0A0, 1 #FFA00000
emitter ring
  count 1
  bursts 0.25 1
  lifetime 0.7
  lifetimeRandom 0
  radius 0
  speed 0
  gravity 0
  texture textures/mkfx/ring.png
  facing flat
  offset 0 0.03 0
  size 0 0.2, 1 3 out
  color 0 #FFE070D0, 1 #FFE07000
  light 2
  lightRange 6
emitter glitter
  count 30
  lifetime 1.4
  lifetimeRandom 0.5
  radius 0.7
  spread 1
  speed 1.5
  gravity -0.7
  drag 1
  texture textures/mkfx/star.png
  size 0 0, 0.2 0.16, 0.8 0.1, 1 0
  color 0 #FFFFFF, 1 #FFC04000
)"},
        {"pickup", trn("Pickup sparkle"), R"(@format effect 2
emitter glow
  count 1
  lifetime 0.25
  lifetimeRandom 0
  radius 0
  speed 0
  gravity 0
  texture textures/mkfx/glow.png
  size 0 1.2, 1 0.1
  color 0 #FFF6C0, 1 #FFD04000
emitter stars
  count 12
  lifetime 0.55
  lifetimeRandom 0.4
  radius 0.15
  spread 1
  speed 2.5
  speedRandom 0.5
  gravity -0.4
  drag 4
  texture textures/mkfx/star.png
  size 0 0.25, 1 0
  color 0 #FFFFFF, 1 #FFC83000
)"},
        {"portal", trn("Portal"), R"(@format effect 2
emitter core
  count 0
  rate 6
  duration 1
  loop yes
  prewarm 1
  lifetime 1
  offset 0 1.1 0
  radius 0.05
  speed 0
  gravity 0
  texture textures/mkfx/glow.png
  size 0 1.4, 1 1.8
  color 0 #6040FF00, 0.5 #8060FF80, 1 #6040FF00
  light 1.2
  lightRange 6
emitter swirl
  count 0
  rate 90
  duration 1
  loop yes
  prewarm 1.5
  lifetime 1.2
  lifetimeRandom 0.3
  shape ring
  radius 1
  direction 0 0 1
  spread 0
  offset 0 1.1 0
  speed 0.1
  gravity 0
  drag 0
  orbit 0.7
  radial -0.55
  texture textures/mkfx/glow.png
  size 0 0.06, 0.3 0.22, 1 0.05
  color 0 #60D0FF00, 0.2 #80C0FF, 1 #A040FF00
)"},
        {"teleport", trn("Teleport"), R"(@format effect 2
emitter gather
  count 0
  rate 160
  duration 0.5
  lifetime 0.45
  radius 1.4
  spread 1
  speed 0
  gravity 0
  drag 0
  attract 14
  draw stretched
  stretch 0.05
  texture textures/mkfx/spark.png
  size 0.06
  color 0 #80E0FF00, 0.3 #80E0FF, 1 #FFFFFF
emitter flash
  count 1
  delay 0.55
  lifetime 0.3
  lifetimeRandom 0
  radius 0
  speed 0
  gravity 0
  texture textures/mkfx/flare.png
  size 0 3, 1 0.2 out
  color 0 #FFFFFF, 1 #40A0FF00
  light 3
  lightRange 8
)"},
        {"aura", trn("Aura"), R"(@format effect 2
param tint #FFFFFF
emitter wisps
  count 0
  rate 24
  duration 1
  loop yes
  prewarm 1
  space local
  lifetime 1.2
  lifetimeRandom 0.3
  shape ring
  radius 0.55
  spread 0
  speed 0.9
  speedRandom 0.4
  gravity -0.3
  orbit 0.4
  noise 1
  texture textures/mkfx/soft.png
  size 0 0.05, 0.3 0.22, 1 0
  color 0 #60C0FF00, 0.3 #60C0FFC0, 1 #3060FF00 * tint
)"},
        {"debris", trn("Debris"), R"(@format effect 2
emitter chunks
  count 24
  lifetime 2
  lifetimeRandom 0.3
  radius 0.2
  spread 0.7
  speed 6
  speedRandom 0.6
  gravity 14
  drag 0.2
  collide floor
  bounce 0.35
  friction 0.4
  texture textures/mkfx/shard.png
  blend alpha
  spin 1.2
  size 0.08 | 0.22
  color 0 #8A8078, 0.8 #8A8078, 1 #8A807800
emitter dust
  count 12
  lifetime 1
  radius 0.3
  spread 1
  speed 2
  gravity -0.2
  drag 3
  texture textures/mkfx/smoke.png
  blend alpha
  size 0 0.3, 1 1.4 out
  color 0 #A8988860, 1 #A8988800
)"},
        {"firework", trn("Firework"), R"(@format effect 2
emitter rocket
  count 1
  lifetime 0.9
  lifetimeRandom 0
  radius 0
  spread 0.08
  speed 7
  speedRandom 0.1
  gravity 3
  drag 0
  texture textures/mkfx/glow.png
  size 0.16
  color #FFF0C0
emitter trail
  from rocket
  when birth
  count 0
  rate 50
  duration 0.9
  lifetime 0.35
  radius 0
  speed 0.2
  gravity 0
  texture textures/mkfx/glow.png
  size 0 0.09, 1 0
  color 0 #FFC060, 1 #FF400000
emitter burst
  from rocket
  count 110
  lifetime 1.3
  lifetimeRandom 0.3
  radius 0.02
  spread 1
  speed 6
  speedRandom 0.15
  gravity 2.5
  drag 1.6
  draw stretched
  stretch 0.04
  texture textures/mkfx/spark.png
  size 0 0.1, 1 0.02
  color 0 #FFFFFF, 0.2 #FF60A0, 1 #8020FF00 | 0 #FFFFFF, 0.2 #40E0FF, 1 #2040FF00
  light 0.3
)"},
        {"tornado", trn("Tornado"), R"(@format effect 2
emitter dust
  rate 80
  loop yes
  duration 2
  count 0
  lifetime 3
  lifetimeRandom 0.2
  shape ring
  radius 0.5
  speed 0
  gravity 0
  texture textures/mkfx/smoke.png
  blend alpha
  size 0 0.2, 1 0.9 | 0 0.3, 1 1.2
  color 0 #A8977800, 0.15 #A8977890, 0.7 #8C7C6470, 1 #8C7C6400
  spin 1
  sort distance
  graph
    node 1 step 52 0
    node 2 axis 0 0
    set 2 center 0 0 0
    node 3 position 0 13
    node 4 split 12 13
    node 5 formula 27 0
    set 5 text a * 5 + b * ((0.25 + 0.35 * d) - c) * 5 + vec(0, 1.3, 0)
    node 6 note 27 15
    set 6 text a: around the axis\nb: back to the funnel's width, which grows with the height d\nvec: upward
    link 2.around 5.a
    link 2.outward 5.b
    link 2.distance 5.c
    link 3.position 4.vector
    link 4.y 5.d
    link 5.result 1.velocity
emitter bits
  rate 25
  loop yes
  duration 2
  count 0
  lifetime 2.5
  shape ring
  radius 0.9
  speed 0
  gravity 0
  texture textures/mkfx/leaf.png
  blend alpha
  size 0.08 | 0.14
  spin 6
  color 0 #6B5A3CFF, 0.85 #6B5A3CFF, 1 #6B5A3C00
  graph
    node 1 step 42 0
    node 2 axis 0 0
    set 2 center 0 0 0
    node 3 formula 16 0
    set 3 text a * 7 + b * (1.1 - c) * 3 + vec(0, 1.1, 0)
    node 4 swirl 16 13
    set 4 size 0.8
    set 4 strength 2
    node 5 add 31 0
    link 2.around 3.a
    link 2.outward 3.b
    link 2.distance 3.c
    link 3.result 5.a
    link 4.vector 5.b
    link 5.result 1.velocity
)"},
        {"charge", trn("Energy charge"), R"(@format effect 2
emitter energy
  count 0
  rate 220
  duration 1
  lifetime 1.6
  lifetimeRandom 0
  shape sphere
  radius 1.3
  offset 0 1 0
  speed 0
  gravity 0
  drag 1.5
  texture textures/mkfx/glow.png
  size 0 0.08, 0.3 0.26, 1 0.06
  color 0 #40C0FF00, 0.2 #40C0FF, 0.7 #FFFFFF, 1 #8060FF00
  graph
    node 1 step 45 0
    node 2 pull 27 0
    set 2 to 0 1 0
    node 3 curve 12 4
    set 3 curve 0 9, 0.5 14 hold, 0.51 -45, 0.6 0
    node 4 axis 0 13
    set 4 center 0 1 0
    node 5 formula 16 13
    set 5 text a + b * 3
    node 6 look 45 13
    node 7 settings 16 22
    node 8 random 0 27
    node 9 age 0 34
    node 10 formula 30 22
    set 10 text a * (0.7 + 0.3 * sin(b * 12 + c * 40))
    link 3.value 2.strength
    link 2.force 5.a
    link 4.around 5.b
    link 5.result 1.force
    link 7.alpha 10.a
    link 9.seconds 10.b
    link 8.value 10.c
    link 10.result 6.alpha
emitter core
  count 1
  lifetime 1.8
  lifetimeRandom 0
  radius 0
  offset 0 1 0
  speed 0
  gravity 0
  texture textures/mkfx/flare.png
  size 0 0, 0.5 0.9 smooth, 0.55 1.8, 1 0
  color 0 #40C0FF40, 0.5 #C0F0FF, 1 #8060FF00
  light 1.5
  lightRange 5
)"},
    };
    return list;
}

const std::vector<mkfx::Preset>& builtinPresets() {
    static const std::vector<mkfx::Preset> list = [] {
        std::vector<mkfx::Preset> out = presets();
        for (const TemplateText& t : templateTexts()) {
            mkfx::Preset p{t.id, t.name, {}};
            parse(t.text, p.fx);
            out.push_back(std::move(p));
        }
        return out;
    }();
    return list;
}

} // namespace mkfx::tool
