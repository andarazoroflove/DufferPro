#!/usr/bin/env python3
"""
Duffer Pro Studio Audio Asset Generator (44.1 kHz Stereo PCM WAV)
Generates high-fidelity synthesized music, authentic golf/environmental SFX,
and SAPI+ffmpeg voice-acted Caddyshack quote WAVs into assets/audio/.
Any WAV can be overridden at runtime by dropping a custom .wav file with
the same filename into assets/audio/.
"""

import math
import os
import random
import struct
import subprocess
import tempfile
import wave

SAMPLE_RATE = 44100
OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "audio")


def clamp(v, lo=-1.0, hi=1.0):
    return lo if v < lo else (hi if v > hi else v)


def write_wav_stereo(path, left, right, normalize_peak=0.88):
    n = min(len(left), len(right))
    peak = 1e-6
    for i in range(n):
        al = abs(left[i])
        ar = abs(right[i])
        if al > peak:
            peak = al
        if ar > peak:
            peak = ar
    scale = normalize_peak / peak if peak > normalize_peak else 1.0
    # Gentle soft limiter + int16 pack
    buf = bytearray(n * 4)
    for i in range(n):
        sl = math.tanh(left[i] * scale)
        sr = math.tanh(right[i] * scale)
        il = int(max(-32767, min(32767, round(sl * 32767.0))))
        ir = int(max(-32767, min(32767, round(sr * 32767.0))))
        struct.pack_into("<hh", buf, i * 4, il, ir)

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(bytes(buf))


def mix_into(dst_l, dst_r, start_idx, mono, gain=1.0, pan=0.0):
    pan_l = math.cos((pan + 1.0) * math.pi * 0.25)
    pan_r = math.sin((pan + 1.0) * math.pi * 0.25)
    n_dst = len(dst_l)
    for i, s in enumerate(mono):
        idx = start_idx + i
        if 0 <= idx < n_dst:
            v = s * gain
            dst_l[idx] += v * pan_l
            dst_r[idx] += v * pan_r


def karplus_strong(freq, dur_sec, brightness=0.55, decay=0.996):
    n_samples = int(dur_sec * SAMPLE_RATE)
    period = max(2, int(round(SAMPLE_RATE / max(40.0, freq))))
    ring = [random.uniform(-1.0, 1.0) for _ in range(period)]
    # Warm pick attack smoothing
    for i in range(1, period):
        ring[i] = 0.6 * ring[i] + 0.4 * ring[i - 1]
    out = [0.0] * n_samples
    pos = 0
    lp = 0.0
    for i in range(n_samples):
        nxt = (pos + 1) % period
        avg = brightness * ring[pos] + (1.0 - brightness) * ring[nxt]
        lp = 0.25 * avg + 0.75 * lp
        ring[pos] = avg * decay
        fade = 1.0
        if i > n_samples - 600:
            fade = max(0.0, (n_samples - i) / 600.0)
        out[i] = (0.7 * ring[pos] + 0.3 * lp) * fade
        pos = nxt
    return out


def synth_kick(dur_sec=0.35, f_start=150.0, f_end=46.0):
    n = int(dur_sec * SAMPLE_RATE)
    out = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = f_end + (f_start - f_end) * math.exp(-t * 36.0)
        ph += 2.0 * math.pi * f / SAMPLE_RATE
        body = math.sin(ph) * math.exp(-t * 9.5)
        click = math.sin(2.0 * math.pi * 1900.0 * t) * math.exp(-t * 180.0) * 0.45
        out[i] = math.tanh((body + click) * 1.45)
    return out


def synth_snare(dur_sec=0.28):
    n = int(dur_sec * SAMPLE_RATE)
    out = [0.0] * n
    ph1 = ph2 = 0.0
    lp = 0.0
    hp_prev = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f1 = 185.0 + 70.0 * math.exp(-t * 50.0)
        ph1 += 2.0 * math.pi * f1 / SAMPLE_RATE
        ph2 += 2.0 * math.pi * (f1 * 1.63) / SAMPLE_RATE
        tone = (math.sin(ph1) * 0.7 + math.sin(ph2) * 0.3) * math.exp(-t * 22.0)
        nz = random.uniform(-1.0, 1.0)
        hp = nz - lp
        lp = lp * 0.78 + nz * 0.22
        hp_prev = hp_prev * 0.5 + hp * 0.5
        snare_env = math.exp(-t * 15.5) + 0.16 * math.exp(-t * 5.2) # 80s gated tail
        out[i] = tone * 0.65 + hp_prev * snare_env * 0.75
    return out


def synth_hihat(open_hat=False):
    dur_sec = 0.36 if open_hat else 0.075
    n = int(dur_sec * SAMPLE_RATE)
    out = [0.0] * n
    freqs = [263.0, 391.0, 540.0, 811.0, 1087.0, 1621.0]
    hp = 0.0
    prev = 0.0
    decay = 7.5 if open_hat else 52.0
    for i in range(n):
        t = i / SAMPLE_RATE
        metal = 0.0
        for f in freqs:
            metal += 1.0 if math.sin(2.0 * math.pi * f * t) >= 0.0 else -1.0
        nz = (metal / 6.0) * 0.45 + random.uniform(-1.0, 1.0) * 0.55
        hp = 0.92 * (hp + nz - prev)
        prev = nz
        out[i] = hp * math.exp(-t * decay) * 0.6
    return out


def synth_crash(dur_sec=1.6):
    n = int(dur_sec * SAMPLE_RATE)
    out = [0.0] * n
    prev = hp = 0.0
    freqs = [311.0, 466.0, 659.0, 987.0, 1480.0, 2217.0]
    for i in range(n):
        t = i / SAMPLE_RATE
        m = sum(math.sin(2.0 * math.pi * f * t) for f in freqs) / 6.0
        nz = m * 0.35 + random.uniform(-1.0, 1.0) * 0.65
        hp = 0.90 * (hp + nz - prev)
        prev = nz
        out[i] = hp * math.exp(-t * 2.2) * (1.0 - math.exp(-t * 140.0))
    return out


def generate_intro_theme():
    """High-energy 128 BPM 80s rock groove inspired by classic country-club montage feel."""
    bpm = 128.0
    step_sec = 60.0 / bpm / 4.0  # 16th note = 0.1171875s
    total_steps = 128            # 8 bars loop (~15.0s)
    n_total = int(total_steps * step_sec * SAMPLE_RATE)
    left = [0.0] * n_total
    right = [0.0] * n_total

    # Chord progression: Em, D, Em, C, D, Em, C, D
    chords = [
        [164.81, 246.94, 329.63, 392.00, 493.88],  # Em
        [146.83, 220.00, 293.66, 369.99, 440.00],  # D
        [164.81, 246.94, 329.63, 392.00, 493.88],  # Em
        [130.81, 196.00, 261.63, 329.63, 392.00],  # C
        [146.83, 220.00, 293.66, 369.99, 440.00],  # D
        [164.81, 246.94, 329.63, 392.00, 493.88],  # Em
        [130.81, 196.00, 261.63, 329.63, 392.00],  # C
        [146.83, 220.00, 293.66, 369.99, 440.00],  # D
    ]

    bass_line = [
        82.41, 0, 82.41, 0, 82.41, 0, 146.83, 0, 82.41, 0, 98.00, 0, 110.00, 0, 82.41, 146.83,
        73.42, 0, 73.42, 0, 73.42, 0, 110.00, 0, 146.83, 0, 110.00, 0, 98.00, 0, 73.42, 0,
        82.41, 0, 82.41, 0, 82.41, 0, 146.83, 0, 82.41, 0, 98.00, 0, 110.00, 0, 123.47, 146.83,
        65.41, 0, 65.41, 0, 130.81, 0, 65.41, 0, 98.00, 0, 110.00, 0, 130.81, 0, 73.42, 0,
        73.42, 0, 73.42, 0, 146.83, 0, 73.42, 0, 110.00, 0, 98.00, 0, 73.42, 0, 98.00, 110.00,
        82.41, 0, 82.41, 0, 164.81, 0, 146.83, 0, 123.47, 0, 110.00, 0, 98.00, 0, 82.41, 0,
        65.41, 0, 65.41, 0, 130.81, 0, 65.41, 0, 98.00, 0, 130.81, 0, 146.83, 0, 98.00, 0,
        73.42, 0, 73.42, 0, 146.83, 0, 110.00, 0, 146.83, 0, 130.81, 0, 110.00, 98.00, 92.50, 73.42,
    ]

    # Bright electric guitar / synth hook melody
    lead_seq = [
        (0, 659.25, 2), (3, 783.99, 2), (6, 739.99, 2), (8, 659.25, 3), (12, 587.33, 2), (14, 659.25, 2),
        (16, 739.99, 3), (20, 659.25, 2), (24, 587.33, 3), (28, 493.88, 4),
        (32, 659.25, 2), (35, 783.99, 2), (38, 880.00, 2), (40, 783.99, 3), (44, 659.25, 2), (46, 587.33, 2),
        (48, 523.25, 3), (52, 587.33, 2), (56, 659.25, 3), (60, 783.99, 4),
        (64, 880.00, 2), (67, 880.00, 2), (70, 783.99, 2), (72, 739.99, 3), (76, 659.25, 2), (78, 587.33, 2),
        (80, 659.25, 3), (84, 783.99, 2), (88, 659.25, 3), (92, 493.88, 4),
        (96, 523.25, 2), (99, 659.25, 2), (102, 783.99, 2), (104, 880.00, 3), (108, 783.99, 2), (110, 659.25, 2),
        (112, 739.99, 4), (118, 587.33, 2), (120, 659.25, 2), (122, 739.99, 2), (124, 880.00, 4),
    ]

    kick = synth_kick()
    snare = synth_snare()
    hat_c = synth_hihat(False)
    hat_o = synth_hihat(True)
    crash = synth_crash()

    strum_mask = [1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0]

    for step in range(total_steps):
        s_idx = int(step * step_sec * SAMPLE_RATE)
        bar = step // 16
        beat_step = step % 16

        # Drums
        if beat_step in (0, 6, 8, 14 if bar % 2 == 0 else 10):
            mix_into(left, right, s_idx, kick, 0.85, 0.0)
        if beat_step in (4, 12) or (step == 127):
            mix_into(left, right, s_idx, snare, 0.72, -0.05)
        if beat_step in (2, 10):
            mix_into(left, right, s_idx, hat_o, 0.34, 0.25)
        elif beat_step % 2 == 0:
            mix_into(left, right, s_idx, hat_c, 0.30, 0.25)
        if step in (0, 64):
            mix_into(left, right, s_idx, crash, 0.38, -0.3)

        # Strummed 6-string bright acoustic/electric guitar chords
        if strum_mask[beat_step]:
            ch = chords[bar]
            for s_i, cf in enumerate(ch):
                pluck = karplus_strong(cf, 0.42, brightness=0.62, decay=0.994)
                mix_into(left, right, s_idx + s_i * 380, pluck, 0.22, -0.35 if (s_i % 2 == 0) else 0.35)

        # Punchy electric slap bass
        bf = bass_line[step]
        if bf > 0:
            bass_dur = step_sec * 1.85
            nb = int(bass_dur * SAMPLE_RATE)
            b_buf = [0.0] * nb
            for j in range(nb):
                t = j / SAMPLE_RATE
                env = (1.0 - math.exp(-t * 140.0)) * math.exp(-t * 5.2)
                w = (math.sin(2.0 * math.pi * bf * t) * 0.72 +
                     math.sin(2.0 * math.pi * bf * 2.0 * t) * 0.36 * math.exp(-t * 16.0) +
                     math.sin(2.0 * math.pi * bf * 3.0 * t) * 0.14 * math.exp(-t * 28.0))
                b_buf[j] = math.tanh(w * 1.5) * env
            mix_into(left, right, s_idx, b_buf, 0.62, 0.0)

    # Analog brass / bright guitar lead hook
    for step, lf, dur_steps in lead_seq:
        s_idx = int(step * step_sec * SAMPLE_RATE)
        dur = dur_steps * step_sec * 1.15
        nl = int(dur * SAMPLE_RATE)
        l_buf = [0.0] * nl
        r_buf = [0.0] * nl
        ks = karplus_strong(lf, dur, brightness=0.68, decay=0.997)
        for j in range(nl):
            t = j / SAMPLE_RATE
            vib = 1.0 + 0.0035 * math.sin(2.0 * math.pi * 5.5 * t) * min(1.0, t * 4.0)
            env = (1.0 - math.exp(-t * 90.0)) * math.exp(-t * 2.6)
            saw1 = 2.0 * ((lf * vib * t) % 1.0) - 1.0
            saw2 = 2.0 * ((lf * 1.004 * vib * t) % 1.0) - 1.0
            synth = (saw1 + saw2) * 0.25 + math.sin(2.0 * math.pi * lf * vib * t) * 0.35
            ks_v = ks[j] if j < len(ks) else 0.0
            l_buf[j] = (synth * 0.45 + ks_v * 0.65) * env
            r_buf[j] = (synth * 0.45 + ks_v * 0.65) * env
        mix_into(left, right, s_idx, l_buf, 0.42, -0.18)
        mix_into(left, right, s_idx, r_buf, 0.42, 0.18)

    write_wav_stereo(os.path.join(OUT_DIR, "intro_theme.wav"), left, right, 0.90)


def generate_rave_laplaya():
    """134 BPM Desert Psy-Rave Track for La Playa Burning Man festival."""
    bpm = 134.0
    step_sec = 60.0 / bpm / 4.0
    total_steps = 128
    n_total = int(total_steps * step_sec * SAMPLE_RATE)
    left = [0.0] * n_total
    right = [0.0] * n_total

    kick = synth_kick(0.28, 165.0, 50.0)
    hat_o = synth_hihat(True)
    snare = synth_snare(0.20)

    # E Phrygian dominant rave arpeggio frequencies
    scale = [329.63, 349.23, 415.30, 440.00, 493.88, 523.25, 587.33, 659.25]
    arp_idx = [0, 2, 4, 7, 4, 2, 1, 2, 0, 3, 5, 7, 5, 3, 2, 1]

    for step in range(total_steps):
        s_idx = int(step * step_sec * SAMPLE_RATE)
        b_step = step % 16

        # 4-on-the-floor punch kick
        if step % 4 == 0:
            mix_into(left, right, s_idx, kick, 0.88, 0.0)
        # Offbeat open hat + snare clap on beats 2 & 4
        if step % 4 == 2:
            mix_into(left, right, s_idx, hat_o, 0.36, 0.22)
        if step % 8 == 4:
            mix_into(left, right, s_idx, snare, 0.45, -0.15)

        # Rolling 16th 303 acid bassline on off-16ths
        if step % 4 != 0:
            bf = 82.41 if (step // 32) % 2 == 0 else (87.31 if (step // 16) % 2 == 1 else 73.42)
            cutoff = 0.22 + 0.45 * (0.5 + 0.5 * math.sin(step * 0.14))
            nb = int(step_sec * 0.92 * SAMPLE_RATE)
            bb = [0.0] * nb
            lp = 0.0
            for j in range(nb):
                t = j / SAMPLE_RATE
                saw = 2.0 * ((bf * t) % 1.0) - 1.0
                lp = lp + cutoff * (saw - lp)
                env = math.exp(-t * 16.0)
                bb[j] = math.tanh(lp * 2.2) * env
            mix_into(left, right, s_idx, bb, 0.46, 0.0)

        # Euphoric supersaw rave arp
        af = scale[arp_idx[(step + (step // 32)) % len(arp_idx)]]
        na = int(step_sec * 1.15 * SAMPLE_RATE)
        al = [0.0] * na
        for j in range(na):
            t = j / SAMPLE_RATE
            s1 = 2.0 * ((af * t) % 1.0) - 1.0
            s2 = 2.0 * ((af * 1.007 * t) % 1.0) - 1.0
            s3 = 2.0 * ((af * 0.993 * t) % 1.0) - 1.0
            env = (1.0 - math.exp(-t * 120.0)) * math.exp(-t * 8.5)
            al[j] = (s1 + s2 + s3) * 0.22 * env
        mix_into(left, right, s_idx, al, 0.34, -0.35 if (step % 2 == 0) else 0.35)

    write_wav_stereo(os.path.join(OUT_DIR, "rave_laplaya.wav"), left, right, 0.84)


def generate_sfx_assets():
    # 1. Golf Club Swings & Ball Impacts
    def gen_swing(dur, impact_f, body_f, whoosh_hz, wood_knock=0.0):
        n = int(dur * SAMPLE_RATE)
        l = [0.0] * n
        r = [0.0] * n
        lp = 0.0
        for i in range(n):
            t = i / SAMPLE_RATE
            # Pre-impact whoosh -> crisp impact at t=0.07s
            ti = t - 0.07
            whoosh = 0.0
            if t < 0.16:
                nz = random.uniform(-1.0, 1.0)
                lp = lp * 0.82 + nz * 0.18
                whoosh = (nz - lp) * math.exp(-((t - 0.055) ** 2) / 0.0012) * 0.45
            crack = 0.0
            if ti >= 0.0:
                c1 = math.sin(2.0 * math.pi * impact_f * ti) * math.exp(-ti * 140.0)
                c2 = math.sin(2.0 * math.pi * body_f * ti) * math.exp(-ti * 55.0)
                c3 = random.uniform(-1.0, 1.0) * math.exp(-ti * 95.0) * 0.6
                tw = math.sin(2.0 * math.pi * wood_knock * ti) * math.exp(-ti * 75.0) if wood_knock > 0 else 0.0
                flight = random.uniform(-1.0, 1.0) * math.exp(-ti * 6.5) * 0.18
                crack = c1 * 0.65 + c2 * 0.55 + c3 + tw * 0.4 + flight
            v = clamp(whoosh + crack)
            l[i] = v
            r[i] = v
        write_wav_stereo(os.path.join(OUT_DIR, whoosh_hz), l, r, 0.90)

    gen_swing(0.38, 1850.0, 340.0, "sfx_driver.wav", 680.0)
    gen_swing(0.32, 2400.0, 520.0, "sfx_iron.wav", 950.0)
    gen_swing(0.28, 1650.0, 410.0, "sfx_wedge.wav", 0.0)

    # Putter clean brass tock
    n = int(0.16 * SAMPLE_RATE)
    pl = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        pl[i] = (math.sin(2.0 * math.pi * 1120.0 * t) * 0.6 +
                 math.sin(2.0 * math.pi * 440.0 * t) * 0.4 +
                 random.uniform(-0.3, 0.3) * math.exp(-t * 200.0)) * math.exp(-t * 48.0)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_putter.wav"), pl, pl, 0.85)

    # Cup Sink: Ball rolls over edge + 3 liner rattles + bottom clunk
    n = int(0.55 * SAMPLE_RATE)
    cl = [0.0] * n
    cr = [0.0] * n
    for rattle_t, f in [(0.02, 820.0), (0.09, 980.0), (0.17, 740.0), (0.26, 420.0)]:
        s0 = int(rattle_t * SAMPLE_RATE)
        for j in range(int(0.08 * SAMPLE_RATE)):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                v = (math.sin(2.0 * math.pi * f * t) + 0.5 * math.sin(2.0 * math.pi * f * 1.48 * t)) * math.exp(-t * 42.0)
                cl[s0 + j] += v
                cr[s0 + j] += v
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_cup_sink.wav"), cl, cr, 0.90)

    # Water Splash (kerplunk + cascading droplets)
    n = int(0.75 * SAMPLE_RATE)
    wl = [0.0] * n
    wr = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f_drop = 380.0 - 220.0 * math.exp(-t * 24.0) + 180.0 * math.exp(-t * 8.0)
        ph += 2.0 * math.pi * f_drop / SAMPLE_RATE
        plunk = math.sin(ph) * math.exp(-t * 14.0) * 0.7
        spray = random.uniform(-1.0, 1.0) * math.exp(-t * 5.2) * (1.0 - math.exp(-t * 70.0)) * 0.65
        wl[i] = plunk + spray * 0.9
        wr[i] = plunk + spray * 1.05
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_water_splash.wav"), wl, wr, 0.88)

    # Sand Trap Thud + Grit Spray
    n = int(0.45 * SAMPLE_RATE)
    sl = [0.0] * n
    sr = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        thump = math.sin(2.0 * math.pi * (95.0 - 45.0 * min(1.0, t * 8.0)) * t) * math.exp(-t * 18.0) * 0.75
        grit = random.uniform(-1.0, 1.0) * math.exp(-t * 7.8) * 0.55
        sl[i] = thump + grit
        sr[i] = thump + grit * 0.92
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_sand_splash.wav"), sl, sr, 0.86)

    # Fist Fight Scuffle (Punch smack + comedic scuffle + grunt thuds)
    n = int(0.65 * SAMPLE_RATE)
    fl = [0.0] * n
    fr = [0.0] * n
    for pt, pf in [(0.02, 240.0), (0.16, 185.0), (0.31, 290.0), (0.45, 160.0)]:
        s0 = int(pt * SAMPLE_RATE)
        for j in range(int(0.11 * SAMPLE_RATE)):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                smack = (math.sin(2.0 * math.pi * pf * math.exp(-t * 14.0) * t) * 0.7 +
                         random.uniform(-1.0, 1.0) * 0.6) * math.exp(-t * 28.0)
                fl[s0 + j] += smack * 0.9
                fr[s0 + j] += smack * 1.1
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_fight.wav"), fl, fr, 0.88)

    # Gumball Machine Crash + Spilling Bouncing Marbles
    n = int(0.95 * SAMPLE_RATE)
    gl = [0.0] * n
    gr = [0.0] * n
    for i in range(int(0.28 * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        crash = (math.sin(2.0 * math.pi * 620.0 * t) * 0.4 +
                 math.sin(2.0 * math.pi * 1380.0 * t) * 0.35 +
                 random.uniform(-1.0, 1.0) * 0.85) * math.exp(-t * 11.0)
        gl[i] += crash
        gr[i] += crash
    for m in range(24):
        mt = 0.08 + m * 0.032 + random.uniform(0.0, 0.015)
        mf = random.uniform(1400.0, 3200.0)
        mpan = random.uniform(-0.7, 0.7)
        s0 = int(mt * SAMPLE_RATE)
        for j in range(int(0.04 * SAMPLE_RATE)):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                ping = math.sin(2.0 * math.pi * mf * t) * math.exp(-t * 95.0) * 0.45
                gl[s0 + j] += ping * (1.0 - max(0.0, mpan))
                gr[s0 + j] += ping * (1.0 + min(0.0, mpan))
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_gumball_crash.wav"), gl, gr, 0.88)

    # Mechanical Cash Register Cha-Ching
    n = int(0.55 * SAMPLE_RATE)
    rl = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        drawer = (random.uniform(-0.6, 0.6) if t < 0.07 else 0.0) * math.exp(-t * 20.0)
        b1 = math.sin(2.0 * math.pi * 2093.0 * max(0.0, t - 0.06)) * math.exp(-max(0.0, t - 0.06) * 9.0) if t >= 0.06 else 0.0
        b2 = math.sin(2.0 * math.pi * 2637.0 * max(0.0, t - 0.14)) * math.exp(-max(0.0, t - 0.14) * 6.5) if t >= 0.14 else 0.0
        rl[i] = drawer + (b1 + b2) * 0.55
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_cash_register.wav"), rl, rl, 0.86)

    # Environmental Spaced Audio Assets
    # Birds (3 distinct multi-phrase warbles)
    for b_idx, (f0, f1, rate) in enumerate([(2650.0, 3600.0, 18.0), (3100.0, 4350.0, 26.0), (2150.0, 2950.0, 14.0)], start=1):
        n = int(0.75 * SAMPLE_RATE)
        bl = [0.0] * n
        br = [0.0] * n
        ph = 0.0
        for i in range(n):
            t = i / SAMPLE_RATE
            burst = 0.0
            for bt in (0.04, 0.22, 0.42):
                dt = t - bt
                if 0.0 <= dt < 0.13:
                    burst += math.sin(math.pi * dt / 0.13)
            freq = f0 + (f1 - f0) * (0.5 + 0.5 * math.sin(2.0 * math.pi * rate * t))
            ph += 2.0 * math.pi * freq / SAMPLE_RATE
            v = math.sin(ph) * burst * 0.65
            bl[i] = v * 0.9
            br[i] = v * 0.7
        write_wav_stereo(os.path.join(OUT_DIR, f"env_bird_{b_idx}.wav"), bl, br, 0.75)

    # Distant Dog Bark ("woof! woof!")
    n = int(0.78 * SAMPLE_RATE)
    dl = [0.0] * n
    dr = [0.0] * n
    for bt, dur, fp in [(0.05, 0.15, 210.0), (0.31, 0.18, 195.0)]:
        s0 = int(bt * SAMPLE_RATE)
        nb = int(dur * SAMPLE_RATE)
        ph = 0.0
        lp = 0.0
        for j in range(nb):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                u = t / dur
                f = fp * (1.25 - 0.45 * u)
                ph += 2.0 * math.pi * f / SAMPLE_RATE
                glottal = (math.sin(ph) + 0.55 * math.sin(ph * 2.0) + 0.25 * math.sin(ph * 3.0) +
                           0.2 * random.uniform(-1.0, 1.0))
                lp = lp * 0.75 + glottal * 0.25
                env = math.sin(math.pi * u) ** 0.7
                v = lp * env * 0.8
                dl[s0 + j] += v
                dr[s0 + j] += v * 0.85
    write_wav_stereo(os.path.join(OUT_DIR, "env_dog_bark.wav"), dl, dr, 0.82)

    # Spooky Valkenvania Werewolf Howl (glottal canyon howl + echo)
    for w_idx, base_f in enumerate([230.0, 275.0], start=1):
        n = int(2.8 * SAMPLE_RATE)
        hl = [0.0] * n
        hr = [0.0] * n
        ph = 0.0
        lp = 0.0
        for i in range(n):
            t = i / SAMPLE_RATE
            u = min(1.0, t / 2.2)
            # Sweeps up from base_f -> 1.85*base_f -> falls hauntingly
            curve = math.sin(u * math.pi)
            vib = 1.0 + 0.018 * math.sin(2.0 * math.pi * 5.2 * t)
            f = base_f * (0.85 + 0.95 * (curve ** 0.85)) * vib
            ph += 2.0 * math.pi * f / SAMPLE_RATE
            raw = (math.sin(ph) * 0.75 + math.sin(ph * 2.0) * 0.28 +
                   math.sin(ph * 3.0) * 0.12 + random.uniform(-0.12, 0.12))
            lp = lp * 0.84 + raw * 0.16
            env = (math.sin(u * math.pi) ** 1.1) if t < 2.2 else 0.0
            hl[i] = lp * env
            hr[i] = lp * env
        # Simple stereo canyon slapback echo
        delay_l = int(0.24 * SAMPLE_RATE)
        delay_r = int(0.36 * SAMPLE_RATE)
        for i in range(delay_r, n):
            hl[i] += hr[i - delay_l] * 0.35
            hr[i] += hl[i - delay_r] * 0.30
        write_wav_stereo(os.path.join(OUT_DIR, f"env_werewolf_{w_idx}.wav"), hl, hr, 0.84)

    # Breeze & Water Lapping Shore & Babbling Creek
    n = int(2.2 * SAMPLE_RATE)
    bl = [0.0] * n
    br = [0.0] * n
    lp1 = lp2 = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        swell = math.sin(math.pi * t / 2.2) ** 1.4
        nz = random.uniform(-1.0, 1.0)
        lp1 = lp1 * 0.96 + nz * 0.04
        lp2 = lp2 * 0.93 + lp1 * 0.07
        bl[i] = lp2 * swell * 2.6
        br[i] = (lp2 * 0.85 + lp1 * 0.15) * swell * 2.4
    write_wav_stereo(os.path.join(OUT_DIR, "env_breeze_1.wav"), bl, br, 0.65)

    n = int(2.4 * SAMPLE_RATE)
    sl = [0.0] * n
    sr = [0.0] * n
    lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        # Two gentle wave laps at lake shore
        lap = (math.sin(math.pi * max(0.0, min(1.0, t / 1.15))) ** 1.5) * 0.8 + \
              (math.sin(math.pi * max(0.0, min(1.0, (t - 0.95) / 1.35))) ** 1.4) * 0.65
        nz = random.uniform(-1.0, 1.0)
        lp = lp * 0.89 + nz * 0.11
        sl[i] = lp * lap * 1.4
        sr[i] = (lp * 0.92 + nz * 0.05) * lap * 1.4
    write_wav_stereo(os.path.join(OUT_DIR, "env_shore_1.wav"), sl, sr, 0.72)

    n = int(1.6 * SAMPLE_RATE)
    crl = [0.0] * n
    crr = [0.0] * n
    lp = 0.0
    for b in range(18):
        bs = int(random.uniform(0.02, 1.35) * SAMPLE_RATE)
        bf = random.uniform(350.0, 920.0)
        dur = int(random.uniform(0.06, 0.14) * SAMPLE_RATE)
        pan = random.uniform(-0.6, 0.6)
        for j in range(dur):
            if bs + j < n:
                u = j / dur
                f = bf * (1.0 + 0.6 * u)
                v = math.sin(2.0 * math.pi * f * (j / SAMPLE_RATE)) * math.sin(math.pi * u) * 0.25
                crl[bs + j] += v * (1.0 - max(0.0, pan))
                crr[bs + j] += v * (1.0 + min(0.0, pan))
    for i in range(n):
        nz = random.uniform(-0.18, 0.18)
        lp = lp * 0.88 + nz * 0.12
        e = math.sin(math.pi * i / n) ** 0.5
        crl[i] += lp * e
        crr[i] += lp * e
    write_wav_stereo(os.path.join(OUT_DIR, "env_creek_1.wav"), crl, crr, 0.68)

    # Solid Bark Tree Hit, Rock Clack, Turf Ball Bounce
    n = int(0.24 * SAMPLE_RATE)
    tl = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        knock = (math.sin(2.0 * math.pi * 175.0 * t) * 0.7 + math.sin(2.0 * math.pi * 410.0 * t) * 0.35) * math.exp(-t * 36.0)
        leaves = random.uniform(-1.0, 1.0) * math.exp(-t * 14.0) * 0.45
        tl[i] = knock + leaves
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_tree_hit.wav"), tl, tl, 0.86)

    n = int(0.22 * SAMPLE_RATE)
    kl = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        kl[i] = (math.sin(2.0 * math.pi * 1650.0 * t) * 0.6 + math.sin(2.0 * math.pi * 2420.0 * t) * 0.4 +
                 random.uniform(-0.4, 0.4) * math.exp(-t * 160.0)) * math.exp(-t * 32.0)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_rock_hit.wav"), kl, kl, 0.86)

    n = int(0.14 * SAMPLE_RATE)
    bl2 = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        bl2[i] = (math.sin(2.0 * math.pi * (145.0 - 45.0 * min(1.0, t * 12.0)) * t) * 0.8 +
                  random.uniform(-0.2, 0.2) * math.exp(-t * 60.0)) * math.exp(-t * 28.0)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_ball_bounce.wav"), bl2, bl2, 0.82)

    # Carl Dynamite Explosion (Sub-bass boom + soil/rock debris spray)
    n = int(1.35 * SAMPLE_RATE)
    el = [0.0] * n
    er = [0.0] * n
    ph = lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 135.0 * math.exp(-t * 14.0) + 32.0
        ph += 2.0 * math.pi * f / SAMPLE_RATE
        boom = math.sin(ph) * math.exp(-t * 3.8)
        nz = random.uniform(-1.0, 1.0)
        lp = lp * 0.82 + nz * 0.18
        debris = (nz * 0.55 + lp * 0.65) * math.exp(-t * 2.4) * (1.0 - math.exp(-t * 80.0))
        el[i] = boom * 0.8 + debris * 0.7
        er[i] = boom * 0.8 + debris * 0.65 + (random.uniform(-0.1, 0.1) if t > 0.25 else 0.0) * math.exp(-t * 2.0)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_explosion.wav"), el, er, 0.92)

    # High-Pressure Water Hose Flood
    n = int(1.1 * SAMPLE_RATE)
    hl = [0.0] * n
    hr = [0.0] * n
    lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        env = math.sin(math.pi * t / 1.1) ** 0.45
        nz = random.uniform(-1.0, 1.0)
        lp = lp * 0.62 + nz * 0.38
        jet = (nz - lp * 0.5) * 0.8 + math.sin(2.0 * math.pi * 240.0 * t) * 0.12
        hl[i] = jet * env
        hr[i] = (jet * 0.9 + random.uniform(-0.15, 0.15)) * env
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_hose.wav"), hl, hr, 0.84)

    # Birdie Fanfare & Sad Trombone
    n = int(1.4 * SAMPLE_RATE)
    fl2 = [0.0] * n
    fr2 = [0.0] * n
    fanfare_notes = [(0.00, 523.25, 0.18), (0.14, 659.25, 0.18), (0.28, 783.99, 0.20), (0.44, 1046.50, 0.85)]
    for t0, nf, dur in fanfare_notes:
        s0 = int(t0 * SAMPLE_RATE)
        nn = int(dur * SAMPLE_RATE)
        for j in range(nn):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                e = (1.0 - math.exp(-t * 90.0)) * math.exp(-t * (2.6 if dur > 0.5 else 6.0))
                w = (math.sin(2.0 * math.pi * nf * t) * 0.6 +
                     math.sin(2.0 * math.pi * nf * 2.0 * t) * 0.28 +
                     math.sin(2.0 * math.pi * nf * 0.5 * t) * 0.32) * e
                fl2[s0 + j] += w
                fr2[s0 + j] += w * 0.95
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_birdie_fanfare.wav"), fl2, fr2, 0.88)

    n = int(1.5 * SAMPLE_RATE)
    stl = [0.0] * n
    for idx_n, (t0, f_a, f_b, dur) in enumerate([(0.00, 293.66, 277.18, 0.28), (0.30, 277.18, 261.63, 0.28),
                                                   (0.60, 261.63, 246.94, 0.28), (0.90, 246.94, 218.00, 0.55)]):
        s0 = int(t0 * SAMPLE_RATE)
        nn = int(dur * SAMPLE_RATE)
        ph = 0.0
        for j in range(nn):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                u = t / dur
                f = f_a + (f_b - f_a) * u + (5.0 * math.sin(2.0 * math.pi * 6.0 * t) if idx_n == 3 else 0.0)
                ph += 2.0 * math.pi * f / SAMPLE_RATE
                w = (math.sin(ph) * 0.65 + math.sin(ph * 2.0) * 0.35 + math.sin(ph * 3.0) * 0.15) * math.sin(math.pi * u) ** 0.5
                stl[s0 + j] += w
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_sad_trombone.wav"), stl, stl, 0.84)

    # Boomstick shotgun blast + Bev Whistle + UI Click + Gopher Chuckle + Gumball Gulp
    n = int(0.85 * SAMPLE_RATE)
    shl = [0.0] * n
    lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        nz = random.uniform(-1.0, 1.0)
        lp = lp * 0.72 + nz * 0.28
        shl[i] = math.tanh((nz * 0.7 + lp * 0.8 + math.sin(2.0 * math.pi * 90.0 * t) * 0.5) * 1.8) * math.exp(-t * 5.8)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_boomstick.wav"), shl, shl, 0.90)

    n = int(0.45 * SAMPLE_RATE)
    bwl = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 1350.0 + 750.0 * math.sin(math.pi * min(1.0, t / 0.18)) if t < 0.20 else (1550.0 + 950.0 * math.sin(math.pi * (t - 0.20) / 0.24))
        ph += 2.0 * math.pi * f / SAMPLE_RATE
        env = math.sin(math.pi * min(1.0, t / 0.20)) if t < 0.20 else math.sin(math.pi * min(1.0, (t - 0.20) / 0.25))
        bwl[i] = (math.sin(ph) + 0.15 * math.sin(ph * 2.0)) * env
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_bev_whistle.wav"), bwl, bwl, 0.82)

    n = int(0.05 * SAMPLE_RATE)
    uil = [math.sin(2.0 * math.pi * 950.0 * (i / SAMPLE_RATE)) * math.exp(-(i / SAMPLE_RATE) * 110.0) for i in range(n)]
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_ui_click.wav"), uil, uil, 0.78)

    n = int(0.42 * SAMPLE_RATE)
    gcl = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 420.0 + 220.0 * math.sin(2.0 * math.pi * 16.0 * t)
        ph += 2.0 * math.pi * f / SAMPLE_RATE
        gcl[i] = math.sin(ph) * (0.5 + 0.5 * math.sin(2.0 * math.pi * 12.0 * t)) * math.exp(-t * 5.0)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_gopher_chuckle.wav"), gcl, gcl, 0.82)

    n = int(0.38 * SAMPLE_RATE)
    ggl = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 620.0 * math.exp(-t * 6.0) + 120.0
        ph += 2.0 * math.pi * f / SAMPLE_RATE
        ggl[i] = math.sin(ph) * math.exp(-t * 8.0)
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_gopher_gulp.wav"), ggl, ggl, 0.85)


def generate_voice_quotes():
    """Render distinct character Caddyshack-inspired spoken WAV clips via SAPI + ffmpeg DSP."""
    quotes = [
        # Clickable Caddy Shack quotes
        ("quote_coke_1.wav", "Microsoft David Desktop", -1, "pitch=1.08,eq=low=4:mid=3",
         "Well, then you ain't gettin' no Coke!"),
        ("quote_coke_2.wav", "Microsoft David Desktop", 1, "pitch=1.18,eq=low=-2:mid=4",
         "I ain't paying fifty cents for no Coke!"),
        ("quote_coke_3.wav", "Microsoft David Desktop", -2, "pitch=0.88,eq=low=5:mid=-2",
         "Hey! Pick up that blood!"),
        ("quote_coke_4.wav", "Microsoft David Desktop", -1, "pitch=0.84,eq=low=4:mid=4",
         "You'll get nothing and like it!"),
        ("quote_coke_5.wav", "Microsoft David Desktop", 0, "pitch=0.90,eq=low=3:mid=5",
         "How about a Fresca? Hmm? Hmm?"),
        ("quote_coke_6.wav", "Microsoft David Desktop", 0, "pitch=1.03,eq=low=2:mid=2",
         "A flute with no holes is not a flute!"),
        ("quote_coke_7.wav", "Microsoft David Desktop", 1, "pitch=1.05,eq=low=2:mid=4",
         "Miss it Noonan! Miss it!"),
        ("quote_coke_8.wav", "Microsoft David Desktop", -1, "pitch=0.95,eq=low=3:mid=3",
         "Don't sell yourself short Judge, you're a tremendous slouch!"),
        # Carl Spackler / Drinks / Golfer quotes
        ("quote_carl_1.wav", "Microsoft David Desktop", -1, "pitch=0.91,eq=low=4:mid=2",
         "Cinderella story! Outta nowhere! Tears in his eyes!"),
        ("quote_carl_2.wav", "Microsoft David Desktop", -1, "pitch=0.92,eq=low=3:mid=2",
         "So I got that goin' for me, which is nice!"),
        ("quote_carl_3.wav", "Microsoft David Desktop", -2, "pitch=0.89,eq=low=4:mid=2",
         "In the immortal words of Jean Paul Sartre, au revoir, gopher!"),
        ("quote_bev_1.wav", "Microsoft Zira Desktop", 1, "pitch=1.06,eq=low=0:mid=3",
         "Cold drinks! Ice cold beer, Frescas, and sodas!"),
        ("quote_golfer_1.wav", "Microsoft David Desktop", -1, "pitch=0.98,eq=low=2:mid=2",
         "Be the ball, Danny. Be the ball!"),
        ("quote_golfer_2.wav", "Microsoft David Desktop", 0, "pitch=0.94,eq=low=2:mid=5",
         "Oh, this is the worst looking hat I ever saw!"),
    ]

    with tempfile.TemporaryDirectory() as tmpdir:
        ps_lines = ["Add-Type -AssemblyName System.Speech"]
        ps_lines.append("$s = New-Object System.Speech.Synthesis.SpeechSynthesizer")
        raw_files = []
        for fname, voice, rate, _, text in quotes:
            raw_wav = os.path.join(tmpdir, "raw_" + fname)
            raw_files.append((raw_wav, fname))
            safe_txt = text.replace("'", "''")
            ps_lines.append(f"try {{ $s.SelectVoice('{voice}') }} catch {{}}")
            ps_lines.append(f"$s.Rate = {rate}")
            ps_lines.append(f"$s.SetOutputToWaveFile('{raw_wav}')")
            ps_lines.append(f"$s.Speak('{safe_txt}')")
        ps_lines.append("$s.SetOutputToNull(); $s.Dispose()")

        ps_path = os.path.join(tmpdir, "gen_quotes.ps1")
        with open(ps_path, "w", encoding="utf-8") as fp:
            fp.write("\n".join(ps_lines))

        subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ps_path],
                       check=True)

        for idx, (raw_wav, fname) in enumerate(raw_files):
            _, _, _, pitch_cfg, _ = quotes[idx]
            pitch_val = float(pitch_cfg.split("pitch=")[1].split(",")[0])
            out_wav = os.path.join(OUT_DIR, fname)
            # Outdoor country-club projection: pitch shift via asetrate+aresample, slight warmth + reverb
            new_rate = int(44100 * pitch_val)
            af = (f"aresample=44100,asetrate={new_rate},aresample=44100,"
                  f"highpass=f=110,lowpass=f=5200,aecho=0.8:0.5:35:0.18,volume=1.6")
            subprocess.run([
                "ffmpeg", "-y", "-loglevel", "error",
                "-i", raw_wav,
                "-af", af,
                "-ar", "44100", "-ac", "2", "-c:a", "pcm_s16le",
                out_wav
            ], check=True)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    print(f"Generating studio 44.1 kHz WAV assets in {OUT_DIR}...")
    generate_intro_theme()
    print("  [1/4] Generated intro_theme.wav")
    generate_rave_laplaya()
    print("  [2/4] Generated rave_laplaya.wav")
    generate_sfx_assets()
    print("  [3/4] Generated golf/action/environmental SFX WAVs")
    generate_voice_quotes()
    print("  [4/4] Generated 14 Caddyshack voice-acted quote WAVs")
    print("All audio assets generated cleanly!")


if __name__ == "__main__":
    main()
