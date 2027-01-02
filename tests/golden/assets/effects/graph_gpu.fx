@format effect 2

emitter spiral
  gpu yes
  count 120
  lifetime 1.5
  lifetimeRandom 0
  radius 0.3
  speed 0
  gravity 0
  size 0.12
  graph
    node 1 step 33 0
    node 2 axis 0 0
    set 2 center 0 0 0
    node 3 formula 13 0
    set 3 text a * 4 + b * (1 - c) * 3 + vec(0, 1.2, 0)
    node 4 look 33 14
    node 5 number 0 14
    node 6 formula 13 14
    set 6 text frac(a / 12)
    node 7 gradient 22 20
    set 7 gradient 0 #3050FF, 0.5 #FF6020, 1 #FFF0C0
    link 2.around 3.a
    link 2.outward 3.b
    link 2.distance 3.c
    link 3.result 1.velocity
    link 5.number 6.a
    link 6.result 7.x
    link 7.color 4.color
