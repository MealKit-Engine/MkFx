// Rings that open over the particle's life
void surfParticle(inout ParticleSurface s)
{
    float d = length(s.uv - 0.5) * 2.0;
    s.alpha *= step(abs(d - 0.2 - s.life * 0.6), 0.1);
    s.color *= 1.0 + s.random;
}
