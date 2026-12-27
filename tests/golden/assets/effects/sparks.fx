@format effect 2

emitter sparks
  count 60
  lifetime 1.2
  spread 0.5
  speed 7
  gravity 9
  drag 0.4
  collide world
  bounce 0.5
  draw stretched
  stretch 0.05
  size 0 0.06, 1 0.02
  color 0 #FFF4C8, 0.4 #FFB040, 1 #FF5A1400
  sort distance

emitter puff
  from sparks
  when collision
  count 1
  lifetime 0.4
  speed 0.3
  gravity 0
  size 0 0.05, 1 0.25
  color 0 #C8C0B0A0, 1 #C8C0B000
  blend alpha
