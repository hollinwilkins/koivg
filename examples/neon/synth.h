// neon's sounds, made as they play (no sound files): a voice a sound, each
// a waveform (or noise through a falling lowpass) swept from one pitch to
// another under an envelope, mixed in miniaudio's callback. The game asks
// for sounds from its own thread: a queue only it writes and only the
// callback reads.
#ifndef NEON_SYNTH_H
#define NEON_SYNTH_H

typedef enum synth_sound
{
    synth_shoot,
    synth_spawn,
    synth_pop,          // a small enemy gone
    synth_boom,         // a big one
    synth_shard,        // a multiplier shard picked up (pitch: the multiplier)
    synth_die,          // the ship lost
    synth_bomb,
    synth_ready,        // a game begun
    synth_sound_n,
} synth_sound;

// the audio device started (0: none, the game plays silent)
int synth_start(void);
void synth_stop(void);
// a sound, panned -1 (left) .. 1 (right), its pitch scaled by pitch
void synth_play(synth_sound sound, float pan, float pitch);
// all sounds' volume, 0..1
void synth_volume(float volume);

#endif
