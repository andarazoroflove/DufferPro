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


class MidiBuilder:
    """Pure-Python Standard MIDI File (Type 1) builder for FluidSynth studio rendering."""

    def __init__(self, bpm=120, ppq=480):
        self.bpm = bpm
        self.ppq = ppq
        self.tracks = []

    def add_track(self):
        events = []
        self.tracks.append(events)
        return events

    def _varlen(self, val):
        out = [val & 0x7F]
        val >>= 7
        while val > 0:
            out.append((val & 0x7F) | 0x80)
            val >>= 7
        out.reverse()
        return bytes(out)

    def _sec_to_tick(self, beat):
        return max(0, int(round(beat * self.ppq)))

    def program_change(self, trk, ch, prog, beat=0.0):
        trk.append((self._sec_to_tick(beat), bytes([0xC0 | (ch & 0xF), prog & 0x7F])))

    def cc(self, trk, ch, ctrl, val, beat=0.0):
        trk.append((self._sec_to_tick(beat), bytes([0xB0 | (ch & 0xF), ctrl & 0x7F, max(0, min(127, int(val)))])))

    def note(self, trk, ch, pitch, vel, beat_start, beat_dur):
        t0 = self._sec_to_tick(beat_start)
        t1 = max(t0 + 12, self._sec_to_tick(beat_start + beat_dur))
        p = max(12, min(120, int(pitch)))
        v = max(8, min(127, int(vel)))
        trk.append((t0, bytes([0x90 | (ch & 0xF), p, v])))
        trk.append((t1, bytes([0x80 | (ch & 0xF), p, 0])))

    def chord(self, trk, ch, pitches, vel, beat_start, beat_dur, strum_beats=0.0):
        for i, p in enumerate(pitches):
            self.note(trk, ch, p, vel, beat_start + i * strum_beats, beat_dur)

    def save(self, path):
        all_tracks = []
        # Track 0: tempo meta
        us_per_quarter = int(round(60000000.0 / self.bpm))
        t0_bytes = bytearray()
        t0_bytes += b"\x00\xFF\x51\x03" + struct.pack(">I", us_per_quarter)[1:]
        t0_bytes += b"\x00\xFF\x2F\x00"
        all_tracks.append(bytes(t0_bytes))

        for trk in self.tracks:
            trk_sorted = sorted(trk, key=lambda e: e[0])
            buf = bytearray()
            last_t = 0
            for t, msg in trk_sorted:
                dt = max(0, t - last_t)
                last_t = t
                buf += self._varlen(dt) + msg
            buf += b"\x00\xFF\x2F\x00"
            all_tracks.append(bytes(buf))

        with open(path, "wb") as f:
            f.write(b"MThd" + struct.pack(">IHHH", 6, 1, len(all_tracks), self.ppq))
            for tb in all_tracks:
                f.write(b"MTrk" + struct.pack(">I", len(tb)) + tb)


def render_midi_to_loop_wav(midi_builder, out_wav_path, loop_beats, tmp_dir, tag,
                            af_extra="", lead_trim_sec=0.0):
    """Render SMF via FluidSynth FluidR3_GM.sf2 and master into seamless 44.1kHz stereo loop."""
    mid_win = os.path.join(tmp_dir, f"{tag}.mid")
    raw_win = os.path.join(tmp_dir, f"{tag}_raw.wav")
    midi_builder.save(mid_win)

    def to_wsl(win_p):
        p = os.path.abspath(win_p).replace("\\", "/")
        return f"/mnt/{p[0].lower()}{p[2:]}"

    mid_wsl = to_wsl(mid_win)
    raw_wsl = to_wsl(raw_win)
    cmd = (
        f"fluidsynth -ni -q -g 0.82 -R 1 -C 1 -r {SAMPLE_RATE} "
        f"-F '{raw_wsl}' /usr/share/sounds/sf2/FluidR3_GM.sf2 '{mid_wsl}'"
    )
    subprocess.run(["wsl", "-d", "Debian", "--", "bash", "-c", cmd], check=True)

    loop_sec = loop_beats * (60.0 / midi_builder.bpm)
    start_sec = max(0.0, lead_trim_sec)
    # Crossfade loop tail back over start for click-free seamless looping, warm EQ + comp + loudnorm
    # Trim exact loop_sec first, then apply warm studio chain & tail overlap crossfade via atrim
    # True equal-power 0.85s tail-to-head overlap crossfade for zero-seam looping
    tail_sec = 0.85
    filt = (
        f"[0:a]atrim=start={start_sec:.4f}:duration={loop_sec + tail_sec:.4f},asetpts=PTS-STARTPTS,"
        f"asplit=2[main][tail];"
        f"[main]atrim=start=0:duration={loop_sec:.4f},asetpts=PTS-STARTPTS,"
        f"afade=t=in:st=0:d={tail_sec:.4f}:curve=qsin[m1];"
        f"[tail]atrim=start={loop_sec:.4f}:duration={tail_sec:.4f},asetpts=PTS-STARTPTS,"
        f"afade=t=out:st=0:d={tail_sec:.4f}:curve=qsin[t0];"
        f"[m1][t0]amix=inputs=2:duration=first:weights=1 1:normalize=0,"
        f"highpass=f=36,equalizer=f=125:t=q:w=1.2:g=1.6,equalizer=f=3600:t=q:w=1.3:g=-2.2,"
        f"lowpass=f=9500,"
        f"acompressor=threshold=-18dB:ratio=2.2:attack=16:release=180"
        f"{(',' + af_extra) if af_extra else ''},"
        f"loudnorm=I=-18:TP=-2.0:LRA=9[out]"
    )
    subprocess.run([
        "ffmpeg", "-y", "-loglevel", "error",
        "-i", raw_win,
        "-filter_complex", filt, "-map", "[out]",
        "-ar", str(SAMPLE_RATE), "-ac", "2", "-c:a", "pcm_s16le",
        out_wav_path
    ], check=True)


def _human_vel(base, j=7):
    return max(20, min(124, int(base + random.randint(-j, j))))


def generate_intro_theme(tmp_dir):
    """Full-band 122 BPM 1980s country-club rock/pop anthem rendered with FluidR3_GM."""
    random.seed(1980)
    mb = MidiBuilder(bpm=122, ppq=480)
    # Channels: 0 Piano, 1 Finger/Slap Bass, 2 Overdrive Guitar, 3 Clean Strat, 4 Brass, 5 Rock Organ, 9 Drums
    t_piano = mb.add_track()
    t_bass = mb.add_track()
    t_lead = mb.add_track()
    t_clean = mb.add_track()
    t_brass = mb.add_track()
    t_organ = mb.add_track()
    t_drums = mb.add_track()

    mb.program_change(t_piano, 0, 1)    # Bright Acoustic Piano
    mb.cc(t_piano, 0, 10, 48)
    mb.cc(t_piano, 0, 91, 42)
    mb.program_change(t_bass, 1, 33)    # Electric Bass Finger
    mb.cc(t_bass, 1, 10, 64)
    mb.program_change(t_lead, 2, 29)    # Overdriven Guitar
    mb.cc(t_lead, 2, 10, 78)
    mb.cc(t_lead, 2, 91, 55)
    mb.program_change(t_clean, 3, 27)   # Electric Guitar Clean
    mb.cc(t_clean, 3, 10, 40)
    mb.cc(t_clean, 3, 93, 45)
    mb.program_change(t_brass, 4, 61)   # Brass Section
    mb.cc(t_brass, 4, 10, 86)
    mb.cc(t_brass, 4, 91, 48)
    mb.program_change(t_organ, 5, 18)   # Rock Organ
    mb.cc(t_organ, 5, 10, 56)
    mb.program_change(t_drums, 9, 16)   # Power Drum Kit

    # 8 bars * 4 beats = 32 beats (2 chorus/verse phrases)
    # G - D - Em - C | G - D - C - D (bright uplifting 80s rock anthem!)
    prog = [
        ("G",  43, [55, 59, 62, 67]),
        ("D",  38, [54, 57, 62, 66]),
        ("Em", 40, [52, 55, 59, 64]),
        ("C",  36, [52, 55, 60, 64]),
        ("G",  43, [55, 59, 62, 67]),
        ("D",  38, [54, 57, 62, 66]),
        ("C",  36, [52, 55, 60, 64]),
        ("D",  38, [54, 57, 62, 66]),
    ]

    for bar, (_, bass_root, ch_notes) in enumerate(prog):
        b0 = bar * 4.0
        # Drums: driving rock groove with ghost snares & bar 4/8 tom fills
        for bt in range(4):
            # Kick
            mb.note(t_drums, 9, 36, _human_vel(104), b0 + bt, 0.25) if bt in (0, 2) else None
            if bt == 1:
                mb.note(t_drums, 9, 36, _human_vel(78), b0 + 1.5, 0.20)
            if bt == 3 and bar % 2 == 1:
                mb.note(t_drums, 9, 36, _human_vel(88), b0 + 3.5, 0.20)
            # Snare on 2 & 4
            if bt in (1, 3):
                mb.note(t_drums, 9, 38, _human_vel(102), b0 + bt, 0.25)
            # 8th hats (open on 4&)
            mb.note(t_drums, 9, 42, _human_vel(76), b0 + bt, 0.18)
            mb.note(t_drums, 9, 46 if bt == 3 and bar % 2 == 1 else 42, _human_vel(66), b0 + bt + 0.5, 0.22)
        if bar in (0, 4):
            mb.note(t_drums, 9, 49, 100, b0, 1.5)
        if bar in (3, 7):
            mb.note(t_drums, 9, 47, 90, b0 + 3.25, 0.2)
            mb.note(t_drums, 9, 45, 94, b0 + 3.50, 0.2)
            mb.note(t_drums, 9, 43, 98, b0 + 3.75, 0.2)

        # Driving 8th bass with octave kicks
        bass_pattern = [(0.0, 0, 0.7), (0.75, 12, 0.4), (1.0, 0, 0.6), (1.5, 7, 0.45),
                        (2.0, 0, 0.7), (2.5, 7, 0.45), (3.0, 0, 0.6), (3.5, 12, 0.45)]
        for off, semi, dur in bass_pattern:
            mb.note(t_bass, 1, bass_root + semi, _human_vel(96), b0 + off, dur)

        # Piano comping & warm organ pad
        mb.chord(t_organ, 5, [n - 12 for n in ch_notes], 62, b0, 3.85)
        mb.chord(t_piano, 0, ch_notes, _human_vel(84), b0, 1.4, strum_beats=0.02)
        mb.chord(t_piano, 0, ch_notes, _human_vel(80), b0 + 1.5, 1.4, strum_beats=0.02)
        mb.chord(t_piano, 0, ch_notes, _human_vel(84), b0 + 3.0, 0.85, strum_beats=0.02)

        # Crisp clean Strat syncopated rhythm chops
        for chop in (0.0, 0.75, 1.5, 2.5, 3.0):
            mb.chord(t_clean, 3, [n + 12 for n in ch_notes[:3]], _human_vel(74), b0 + chop, 0.28, strum_beats=0.015)

        # Brass stabs on bar accents
        mb.chord(t_brass, 4, ch_notes, _human_vel(86), b0, 0.45)
        if bar % 2 == 1:
            mb.chord(t_brass, 4, ch_notes, _human_vel(90), b0 + 2.5, 0.55)

    # Catchy soaring lead guitar / brass hook over the 32 beats (repeats cleanly with loop tail)
    hook = [
        (0.0, 74, 0.45), (0.5, 76, 0.45), (1.0, 79, 1.2), (2.5, 78, 0.45), (3.0, 74, 0.9),
        (4.0, 76, 0.7), (4.75, 74, 0.7), (5.5, 71, 1.2), (7.0, 67, 0.9),
        (8.0, 71, 0.45), (8.5, 74, 0.45), (9.0, 76, 1.2), (10.5, 79, 0.9), (11.5, 76, 0.45),
        (12.0, 79, 1.4), (13.5, 76, 0.45), (14.0, 74, 1.6),
        (16.0, 79, 0.45), (16.5, 81, 0.45), (17.0, 83, 1.2), (18.5, 81, 0.45), (19.0, 79, 0.9),
        (20.0, 78, 0.7), (20.75, 79, 0.7), (21.5, 74, 1.3), (23.0, 71, 0.9),
        (24.0, 72, 0.45), (24.5, 74, 0.45), (25.0, 76, 1.2), (26.5, 79, 0.85), (27.5, 76, 0.45),
        (28.0, 78, 1.4), (29.5, 81, 0.5), (30.0, 79, 1.9),
    ]
    # Add an extra bar tail so ringout overlaps cleanly on loop crossfade
    for b_off in (0.0, 32.0):
        if b_off == 0.0:
            for st, p, dur in hook:
                mb.note(t_lead, 2, p, _human_vel(94), st, dur)
        else:
            mb.chord(t_piano, 0, [55, 59, 62, 67], 78, 32.0, 2.0)
            mb.note(t_bass, 1, 43, 88, 32.0, 1.5)
            mb.note(t_drums, 9, 49, 95, 32.0, 1.5)

    render_midi_to_loop_wav(mb, os.path.join(OUT_DIR, "intro_theme.wav"), loop_beats=32.0, tmp_dir=tmp_dir, tag="intro")


def generate_lounge_bushwood(tmp_dir):
    """96 BPM SimGolf-inspired smooth country-club jazz quartet (Upright Bass, Rhodes, Jazz Guitar, Muted Trumpet, Brushes)."""
    random.seed(2002)
    mb = MidiBuilder(bpm=96, ppq=480)
    t_ep = mb.add_track()
    t_bass = mb.add_track()
    t_gtr = mb.add_track()
    t_horn = mb.add_track()
    t_drums = mb.add_track()

    mb.program_change(t_ep, 0, 4)       # Electric Piano 1 (Rhodes)
    mb.cc(t_ep, 0, 10, 44)
    mb.cc(t_ep, 0, 91, 52)
    mb.program_change(t_bass, 1, 32)    # Acoustic Upright Bass
    mb.cc(t_bass, 1, 10, 64)
    mb.program_change(t_gtr, 2, 26)     # Jazz Hollowbody Guitar
    mb.cc(t_gtr, 2, 10, 86)
    mb.cc(t_gtr, 2, 91, 46)
    mb.program_change(t_horn, 3, 59)    # Muted Trumpet
    mb.cc(t_horn, 3, 10, 58)
    mb.cc(t_horn, 3, 91, 58)
    mb.program_change(t_drums, 9, 40)   # Brush Kit

    # 8-bar Fmaj7 - G13 - Em7 - A7b9 - Dm9 - G13 - Cmaj9 - C9 jazz progression
    jazz_bars = [
        ([53, 57, 60, 64], [41, 45, 48, 46]),   # Fmaj7
        ([55, 59, 62, 65], [43, 47, 50, 48]),   # G7
        ([52, 55, 59, 62], [40, 43, 47, 45]),   # Em7
        ([55, 58, 61, 64], [45, 49, 52, 50]),   # A7b9
        ([50, 53, 57, 60, 64], [38, 41, 45, 43]), # Dm9
        ([53, 59, 62, 65], [43, 47, 50, 41]),   # G13
        ([48, 52, 55, 59, 62], [36, 40, 43, 47]), # Cmaj9
        ([48, 52, 55, 58, 62], [36, 40, 43, 41]), # C9
    ]

    swing = 0.66  # Lazy swing triplet ratio
    for bar, (ch, walk) in enumerate(jazz_bars):
        b0 = bar * 4.0
        for bt in range(4):
            # Walking acoustic upright bass
            mb.note(t_bass, 1, walk[bt], _human_vel(88), b0 + bt, 0.92)
            # Swing ride cymbal + brushed snare & pedal hi-hat on 2 & 4
            mb.note(t_drums, 9, 51, _human_vel(68), b0 + bt, 0.4)
            if bt in (0, 2):
                mb.note(t_drums, 9, 51, _human_vel(52), b0 + bt + swing, 0.3)
            if bt in (1, 3):
                mb.note(t_drums, 9, 44, _human_vel(64), b0 + bt, 0.2)
                mb.note(t_drums, 9, 38, _human_vel(48), b0 + bt + swing, 0.25)

        # Warm Rhodes chords & jazz guitar Charleston comping
        mb.chord(t_ep, 0, ch, _human_vel(68), b0, 1.75, strum_beats=0.025)
        mb.chord(t_ep, 0, ch, _human_vel(62), b0 + 2.0 + swing, 1.25, strum_beats=0.025)
        mb.chord(t_gtr, 2, [n + 12 for n in ch[:4]], _human_vel(60), b0 + 1.0 + swing, 0.45, strum_beats=0.02)

    # Relaxed country-club muted trumpet & jazz guitar solo phrases
    mel = [
        (0.0, 69, 1.4), (1.66, 72, 0.6), (2.33, 76, 1.2),
        (4.0, 74, 1.8), (6.0, 71, 0.8), (7.0, 69, 0.7),
        (8.0, 67, 1.6), (10.0, 71, 0.9), (11.0, 74, 0.8),
        (12.0, 73, 1.5), (14.0, 69, 1.4),
        (16.0, 72, 0.7), (16.66, 74, 0.6), (17.33, 76, 1.5), (19.0, 72, 0.8),
        (20.0, 71, 1.8), (22.0, 69, 0.7), (23.0, 67, 0.8),
        (24.0, 64, 2.2), (26.66, 67, 0.7), (27.33, 71, 1.4),
        (29.0, 70, 2.2),
    ]
    for st, p, dur in mel:
        mb.note(t_horn, 3, p, _human_vel(82), st, dur)

    # Tail ring for loop blend
    mb.chord(t_ep, 0, [53, 57, 60, 64], 64, 32.0, 2.0)
    mb.note(t_bass, 1, 41, 82, 32.0, 1.5)

    render_midi_to_loop_wav(mb, os.path.join(OUT_DIR, "lounge_bushwood.wav"), loop_beats=32.0, tmp_dir=tmp_dir, tag="lounge_bush")


def generate_rave_laplaya(tmp_dir):
    """130 BPM Burning Man Desert Electronic Festival loop rendered with FluidR3_GM + club mastering."""
    random.seed(777)
    mb = MidiBuilder(bpm=130, ppq=480)
    t_bass = mb.add_track()
    t_pad = mb.add_track()
    t_synth = mb.add_track()
    t_arp = mb.add_track()
    t_drums = mb.add_track()

    mb.program_change(t_bass, 0, 39)    # Synth Bass 2
    mb.cc(t_bass, 0, 10, 64)
    mb.program_change(t_pad, 1, 89)     # Warm Pad
    mb.cc(t_pad, 1, 10, 52)
    mb.cc(t_pad, 1, 91, 70)
    mb.program_change(t_synth, 2, 90)   # Polysynth
    mb.cc(t_synth, 2, 10, 80)
    mb.cc(t_synth, 2, 91, 64)
    mb.program_change(t_arp, 3, 52)     # Choir Aahs ambient desert texture
    mb.cc(t_arp, 3, 10, 44)
    mb.cc(t_arp, 3, 91, 80)
    mb.program_change(t_drums, 9, 25)   # TR-808 Electronic Drum Kit

    # Em - C - Am - B7/D desert house progression (8 bars = 32 beats)
    bars = [
        (40, [52, 59, 64, 67]),
        (36, [48, 55, 60, 64]),
        (33, [45, 52, 57, 60]),
        (38, [50, 57, 62, 66]),
    ]
    for bar in range(8):
        root, ch = bars[bar % 4]
        b0 = bar * 4.0
        mb.chord(t_pad, 1, ch, 68, b0, 3.9)
        if bar % 2 == 0:
            mb.chord(t_arp, 3, [n + 12 for n in ch[:3]], 54, b0, 3.8)
        for bt in range(4):
            # 4-on-the-floor electronic kick + offbeat open hats + clap on 2 & 4
            mb.note(t_drums, 9, 36, 114, b0 + bt, 0.25)
            mb.note(t_drums, 9, 46, 78, b0 + bt + 0.5, 0.25)
            mb.note(t_drums, 9, 70, 62, b0 + bt + 0.25, 0.12)
            mb.note(t_drums, 9, 70, 62, b0 + bt + 0.75, 0.12)
            if bt in (1, 3):
                mb.note(t_drums, 9, 39, 98, b0 + bt, 0.22)  # Hand clap
            # Pumping offbeat synth bass
            mb.note(t_bass, 0, root, 108, b0 + bt + 0.5, 0.36)
            mb.note(t_bass, 0, root + 12, 86, b0 + bt + 0.75, 0.2)
            # Hypnotic melodic house synth stabs
            stabs = [0.0, 0.75, 1.5, 2.25, 3.0, 3.5]
            for st in stabs:
                note_p = ch[int(st * 2) % len(ch)] + 12
                mb.note(t_synth, 2, note_p, _human_vel(78), b0 + st, 0.28) if bt == 0 else None

    mb.note(t_bass, 0, 40, 96, 32.0, 0.5)
    mb.note(t_drums, 9, 49, 88, 32.0, 1.5)

    render_midi_to_loop_wav(mb, os.path.join(OUT_DIR, "rave_laplaya.wav"), loop_beats=32.0, tmp_dir=tmp_dir, tag="rave_laplaya",
                            af_extra="aecho=0.7:0.55:110|220:0.16|0.09")


def generate_lounge_valkenvania(tmp_dir):
    """112 BPM 3/4 Gothic Manor Waltz for Valkenvania (Harpsichord, Cello, Pizzicato Strings, Church Organ)."""
    random.seed(666)
    mb = MidiBuilder(bpm=112, ppq=480)
    t_harp = mb.add_track()
    t_cello = mb.add_track()
    t_pizz = mb.add_track()
    t_organ = mb.add_track()
    t_timp = mb.add_track()

    mb.program_change(t_harp, 0, 6)     # Harpsichord
    mb.cc(t_harp, 0, 10, 45)
    mb.cc(t_harp, 0, 91, 68)
    mb.program_change(t_cello, 1, 42)   # Cello
    mb.cc(t_cello, 1, 10, 74)
    mb.cc(t_cello, 1, 91, 64)
    mb.program_change(t_pizz, 2, 45)    # Pizzicato Strings
    mb.cc(t_pizz, 2, 10, 82)
    mb.program_change(t_organ, 3, 19)   # Church Organ
    mb.cc(t_organ, 3, 10, 64)
    mb.cc(t_organ, 3, 91, 72)
    mb.program_change(t_timp, 4, 47)    # Timpani

    # 8 bars in 3/4 (24 beats): Dm - Bb - Gm - A7 | Dm - F - E7 - A7
    waltz_bars = [
        (38, [50, 57, 62, 65]),
        (46, [46, 53, 58, 62]),
        (43, [43, 50, 55, 58]),
        (45, [45, 52, 55, 61]),
        (38, [50, 57, 62, 65]),
        (41, [41, 48, 53, 57]),
        (40, [44, 52, 56, 59]),
        (45, [45, 52, 55, 61]),
    ]
    for bar, (root, ch) in enumerate(waltz_bars):
        b0 = bar * 3.0
        # 3/4 Oom-pah-pah gothic waltz accompaniment
        mb.note(t_timp, 4, root, 76, b0, 0.8) if bar % 2 == 0 else None
        mb.chord(t_organ, 3, [root, root + 12], 58, b0, 2.8)
        mb.note(t_pizz, 2, root + 12, 82, b0, 0.4)
        mb.chord(t_pizz, 2, ch, 68, b0 + 1.0, 0.35)
        mb.chord(t_pizz, 2, ch, 66, b0 + 2.0, 0.35)
        # Harpsichord arpeggios
        for sub in range(6):
            mb.note(t_harp, 0, ch[sub % len(ch)] + (12 if sub >= 3 else 0), _human_vel(72), b0 + sub * 0.5, 0.48)

    cello_mel = [
        (0.0, 62, 2.2), (2.5, 65, 0.5),
        (3.0, 64, 1.4), (4.5, 62, 1.4),
        (6.0, 58, 2.2), (8.5, 62, 0.5),
        (9.0, 61, 2.8),
        (12.0, 69, 1.8), (14.0, 67, 0.9),
        (15.0, 65, 1.8), (17.0, 64, 0.9),
        (18.0, 62, 1.4), (19.5, 61, 1.4),
        (21.0, 64, 1.5), (22.5, 61, 1.4),
    ]
    for st, p, dur in cello_mel:
        mb.note(t_cello, 1, p, _human_vel(84), st, dur)

    mb.note(t_pizz, 2, 50, 74, 24.0, 1.0)
    mb.chord(t_organ, 3, [38, 50], 54, 24.0, 1.5)

    render_midi_to_loop_wav(mb, os.path.join(OUT_DIR, "lounge_valkenvania.wav"), loop_beats=24.0, tmp_dir=tmp_dir, tag="lounge_valk")


def generate_sfx_assets():
    # 1. Links 2003 / PGA Tour Physical-Modeling Golf Club Swings & Ball Impacts (zero unfiltered white-noise hiss!)
    def gen_tour_club(fname, dur, modes, thump_f0, thump_f1, divot_amt, divot_lp, air_zip_f):
        n = int(dur * SAMPLE_RATE)
        l = [0.0] * n
        r = [0.0] * n
        w_lp1 = w_lp2 = d_lp1 = d_lp2 = z_lp = 0.0
        t_hit = 0.072
        for i in range(n):
            t = i / SAMPLE_RATE
            nz = random.uniform(-1.0, 1.0)
            # Aerodynamic Doppler downswing swoosh peaking right before impact
            whoosh = 0.0
            if t < t_hit + 0.055:
                # Swept 2-pole low-pass + high-pass aerodynamic air-shear
                cut = 0.06 + 0.24 * max(0.0, min(1.0, t / (t_hit + 0.02)))
                w_lp1 += cut * (nz - w_lp1)
                w_lp2 += cut * (w_lp1 - w_lp2)
                band = w_lp1 - w_lp2 * 0.72
                env_w = math.exp(-((t - (t_hit - 0.010)) ** 2) / 0.00075)
                whoosh = band * env_w * 0.62

            strike_l = strike_r = 0.0
            ti = t - t_hit
            if ti >= 0.0:
                # Modal clubface + urethane ball compression partials
                modal = 0.0
                for mf, mamp, mdec in modes:
                    modal += math.sin(2.0 * math.pi * mf * ti) * mamp * math.exp(-ti * mdec)
                # Core mass-transfer sub-thump (sweeping thump_f0 -> thump_f1)
                f_th = thump_f1 + (thump_f0 - thump_f1) * math.exp(-ti * 48.0)
                thump = math.sin(2.0 * math.pi * f_th * ti) * math.exp(-ti * 34.0) * 0.72
                # Ultra-short 3.5ms filtered compression transient snap
                d_lp1 += divot_lp * (nz - d_lp1)
                d_lp2 += divot_lp * (d_lp1 - d_lp2)
                snap = d_lp1 * math.exp(-ti * 210.0) * 0.85
                # Lush low-passed turf divot shear (irons/wedges)
                divot = d_lp2 * math.exp(-ti * 36.0) * (1.0 - math.exp(-ti * 320.0)) * divot_amt
                # Subtle bandpassed aerodynamic ball-launch dimple zip (fades smoothly in 95ms)
                z_lp += 0.32 * (nz - z_lp)
                zip_s = (z_lp * math.sin(2.0 * math.pi * air_zip_f * ti)) * math.exp(-ti * 24.0) * 0.16
                core = modal + thump + snap + divot + zip_s
                strike_l = core * 1.02
                strike_r = core * 0.98
            l[i] = whoosh * 0.96 + strike_l
            r[i] = whoosh * 1.04 + strike_r
        # Subtle outdoor fairway natural early ambience slap (34ms / 52ms at -22 dB)
        d1, d2 = int(0.034 * SAMPLE_RATE), int(0.052 * SAMPLE_RATE)
        for i in range(d2, n):
            l[i] += r[i - d1] * 0.075
            r[i] += l[i - d2] * 0.065
        write_wav_stereo(os.path.join(OUT_DIR, fname), l, r, 0.88)

    # 460cc Titanium Driver: crisp metallic shell modes + deep 190->74 Hz cavity punch
    gen_tour_club("sfx_driver.wav", 0.38,
                  [(2480.0, 0.54, 92.0), (3740.0, 0.34, 130.0), (1320.0, 0.40, 75.0), (4920.0, 0.18, 175.0)],
                  195.0, 74.0, divot_amt=0.06, divot_lp=0.28, air_zip_f=1450.0)
    # Tour Forged Carbon-Steel Iron: pure dense blade compression + lush fairway turf divot thwack
    gen_tour_club("sfx_iron.wav", 0.34,
                  [(1180.0, 0.52, 85.0), (2290.0, 0.34, 115.0), (3410.0, 0.16, 150.0)],
                  240.0, 92.0, divot_amt=0.58, divot_lp=0.22, air_zip_f=1220.0)
    # Spin-Milled High-Loft Wedge: crisp groove bite + clean grass clip
    gen_tour_club("sfx_wedge.wav", 0.30,
                  [(1560.0, 0.44, 105.0), (2880.0, 0.30, 135.0)],
                  210.0, 88.0, divot_amt=0.66, divot_lp=0.25, air_zip_f=1680.0)

    # Milled Brass/Steel Anser Putter: warm, intimate tour putter "tock" + subtle dimple roll impulse
    n = int(0.18 * SAMPLE_RATE)
    pl = [0.0] * n
    pr = [0.0] * n
    p_lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        nz = random.uniform(-1.0, 1.0)
        p_lp = p_lp * 0.78 + nz * 0.22
        ti = t - 0.012
        v = 0.0
        if ti >= 0.0:
            bell = (math.sin(2.0 * math.pi * 585.0 * ti) * 0.58 +
                    math.sin(2.0 * math.pi * 1360.0 * ti) * 0.32 +
                    math.sin(2.0 * math.pi * 215.0 * ti) * 0.42) * math.exp(-ti * 54.0)
            tap = p_lp * math.exp(-ti * 240.0) * 0.38
            v = bell + tap
        pl[i] = v
        pr[i] = v * 0.98
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_putter.wav"), pl, pr, 0.80)

    # Authentic Links 2003 / PGA Tour Cup Sink: lip catch -> accelerating spiral liner & pin rattle -> deep cup bottom settle!
    n = int(0.62 * SAMPLE_RATE)
    cl = [0.0] * n
    cr = [0.0] * n
    cup_hits = [
        (0.012, 540.0,  0.55, -0.18, 46.0),  # Outer cup liner catch
        (0.082, 1060.0, 0.82,  0.24, 52.0),  # Aluminum flagstick ferrule tap!
        (0.148, 820.0,  0.70, -0.22, 48.0),  # Opposite polycarbonate liner wall
        (0.204, 940.0,  0.52,  0.16, 56.0),  # Rapid spiral rattle 2
        (0.252, 710.0,  0.40, -0.10, 58.0),  # Spiral rattle 3
        (0.302, 215.0,  0.88,  0.00, 28.0),  # Hollow deep bottom-of-cup settle thunk!
    ]
    for rt, rf, amp, pan, dec in cup_hits:
        s0 = int(rt * SAMPLE_RATE)
        c_lp = 0.0
        for j in range(int(0.11 * SAMPLE_RATE)):
            if s0 + j < n:
                t = j / SAMPLE_RATE
                nz = random.uniform(-1.0, 1.0)
                c_lp = c_lp * 0.74 + nz * 0.26
                f_inst = rf * (1.0 - 0.14 * min(1.0, t * 18.0))
                res = (math.sin(2.0 * math.pi * f_inst * t) * 0.68 +
                       math.sin(2.0 * math.pi * (f_inst * 1.54) * t) * 0.32 +
                       c_lp * math.exp(-t * 150.0) * 0.42) * math.exp(-t * dec) * amp
                cl[s0 + j] += res * (1.0 - max(0.0, pan))
                cr[s0 + j] += res * (1.0 + min(0.0, pan))
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_cup_sink.wav"), cl, cr, 0.88)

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

    # Sand Trap Thud + Warm Low-Passed Silica Grain Shower
    n = int(0.45 * SAMPLE_RATE)
    sl = [0.0] * n
    sr = [0.0] * n
    s_lp1 = s_lp2 = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        nz = random.uniform(-1.0, 1.0)
        s_lp1 = s_lp1 * 0.72 + nz * 0.28
        s_lp2 = s_lp2 * 0.76 + s_lp1 * 0.24
        thump = math.sin(2.0 * math.pi * (92.0 - 44.0 * min(1.0, t * 8.0)) * t) * math.exp(-t * 19.0) * 0.78
        grit = s_lp2 * math.exp(-t * 8.5) * (1.0 - math.exp(-t * 140.0)) * 0.72
        sl[i] = thump + grit
        sr[i] = thump + grit * 0.93
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_sand_splash.wav"), sl, sr, 0.84)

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

    # Organic Fairway/Green Turf Ball Landing Thud
    n = int(0.16 * SAMPLE_RATE)
    bl2 = [0.0] * n
    b_lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        b_lp = b_lp * 0.82 + random.uniform(-1.0, 1.0) * 0.18
        thud = math.sin(2.0 * math.pi * (128.0 - 52.0 * min(1.0, t * 14.0)) * t) * math.exp(-t * 32.0) * 0.82
        grass = b_lp * math.exp(-t * 48.0) * 0.34
        bl2[i] = thud + grass
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_ball_bounce.wav"), bl2, bl2, 0.76)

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

    # Subtle Tactile Mahogany/Felt UI Micro-Tap (warm, soft, non-fatiguing!)
    n = int(0.032 * SAMPLE_RATE)
    uil = [0.0] * n
    u_lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        u_lp = u_lp * 0.76 + random.uniform(-1.0, 1.0) * 0.24
        wood = (math.sin(2.0 * math.pi * 340.0 * t) * 0.62 +
                math.sin(2.0 * math.pi * 690.0 * t) * 0.28 +
                u_lp * 0.22) * math.exp(-t * 175.0)
        uil[i] = wood
    write_wav_stereo(os.path.join(OUT_DIR, "sfx_ui_click.wav"), uil, uil, 0.48)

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

    # Warm outdoor acoustic mastering pass for all environmental WAVs (-24 LUFS, soft LPF & 250ms fade edges)
    env_files = [
        ("env_bird_1.wav",     4600),
        ("env_bird_2.wav",     4600),
        ("env_bird_3.wav",     4600),
        ("env_breeze_1.wav",   3400),
        ("env_shore_1.wav",    3400),
        ("env_creek_1.wav",    3400),
        ("env_dog_bark.wav",   3400),
        ("env_werewolf_1.wav", 3400),
        ("env_werewolf_2.wav", 3400),
    ]
    with tempfile.TemporaryDirectory() as env_tmp:
        for ename, lp_hz in env_files:
            epath = os.path.join(OUT_DIR, ename)
            if not os.path.exists(epath):
                continue
            with wave.open(epath, "rb") as wf:
                dur_s = max(0.55, wf.getnframes() / float(wf.getframerate()))
            fade_out_st = max(0.05, dur_s - 0.25)
            af_env = (
                f"highpass=f=65,lowpass=f={lp_hz},"
                f"afade=t=in:st=0:d=0.25:curve=qsin,"
                f"afade=t=out:st={fade_out_st:.3f}:d=0.25:curve=qsin,"
                f"aecho=0.85:0.50:55:0.10,"
                f"loudnorm=I=-24:TP=-4.0:LRA=8"
            )
            tmp_env = os.path.join(env_tmp, "warm_" + ename)
            subprocess.run([
                "ffmpeg", "-y", "-loglevel", "error",
                "-i", epath, "-af", af_env,
                "-ar", str(SAMPLE_RATE), "-ac", "2", "-c:a", "pcm_s16le",
                tmp_env
            ], check=True)
            os.replace(tmp_env, epath)


def generate_voice_quotes():
    """Render warm, calm, natural human neural voices via Microsoft Edge TTS + gentle outdoor mastering."""
    quotes = [
        # Clickable Caddy Shack quotes (slower conversational pacing, subtle pitch, natural pauses)
        ("quote_coke_1.wav", "en-US-RogerNeural", "-12%", "-2Hz",
         "Well... then you ain't gettin' no Coke."),
        ("quote_coke_2.wav", "en-US-GuyNeural", "-10%", "+1Hz",
         "I ain't paying fifty cents... for no Coke."),
        ("quote_coke_3.wav", "en-US-EricNeural", "-12%", "+0Hz",
         "Hey... pick up that blood."),
        ("quote_coke_4.wav", "en-US-ChristopherNeural", "-16%", "-3Hz",
         "You'll get nothing... and like it."),
        ("quote_coke_5.wav", "en-US-AndrewNeural", "-14%", "+0Hz",
         "How about a Fresca?"),
        ("quote_coke_6.wav", "en-US-BrianNeural", "-16%", "-2Hz",
         "A flute with no holes... is not a flute."),
        ("quote_coke_7.wav", "en-US-SteffanNeural", "-12%", "-1Hz",
         "Miss it, Noonan... miss it."),
        ("quote_coke_8.wav", "en-US-AndrewMultilingualNeural", "-15%", "+0Hz",
         "Don't sell yourself short, Judge... you're a tremendous slouch."),
        # Carl Spackler / Drinks / Golfer quotes
        ("quote_carl_1.wav", "en-US-GuyNeural", "-14%", "-3Hz",
         "Cinderella story... outta nowhere... tears in his eyes."),
        ("quote_carl_2.wav", "en-US-ChristopherNeural", "-18%", "-3Hz",
         "So I got that goin' for me... which is nice."),
        ("quote_carl_3.wav", "en-US-RogerNeural", "-15%", "-2Hz",
         "In the immortal words of Jean Paul Sartre... au revoir, gopher."),
        ("quote_bev_1.wav", "en-US-JennyNeural", "-12%", "+1Hz",
         "Cold drinks... ice cold beer, Frescas, and sodas."),
        ("quote_golfer_1.wav", "en-US-BrianNeural", "-16%", "-1Hz",
         "Be the ball, Danny... be the ball."),
        ("quote_golfer_2.wav", "en-US-SteffanNeural", "-12%", "+1Hz",
         "Oh, this is the worst looking hat... I ever saw."),
    ]

    with tempfile.TemporaryDirectory() as tmpdir:
        for fname, voice, rate, pitch, text in quotes:
            raw_mp3 = os.path.join(tmpdir, fname + ".mp3")
            out_wav = os.path.join(OUT_DIR, fname)
            used_edge = False
            for attempt in range(2):
                try:
                    subprocess.run([
                        "python", "-m", "edge_tts",
                        "--voice", voice,
                        f"--rate={rate}",
                        f"--pitch={pitch}",
                        "--text", text,
                        "--write-media", raw_mp3
                    ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
                    used_edge = os.path.exists(raw_mp3) and os.path.getsize(raw_mp3) > 512
                    if used_edge:
                        break
                except Exception as ex:
                    if attempt == 1:
                        print(f"    [WARN] edge-tts fallback for {fname}: {ex}")

            src_file = raw_mp3
            if not used_edge:
                raw_wav = os.path.join(tmpdir, "sapi_" + fname)
                ps_script = (
                    "Add-Type -AssemblyName System.Speech;"
                    "$s=New-Object System.Speech.Synthesis.SpeechSynthesizer;"
                    f"$s.SetOutputToWaveFile('{raw_wav}');"
                    f"$s.Speak('{text.replace(chr(39), chr(39)*2)}');"
                    "$s.SetOutputToNull();$s.Dispose()"
                )
                subprocess.run(["powershell", "-NoProfile", "-Command", ps_script], check=True)
                src_file = raw_wav

            af = (
                "silenceremove=start_periods=1:start_threshold=-45dB,"
                "highpass=f=110,equalizer=f=210:t=q:w=1.1:g=1.8,"
                "equalizer=f=3400:t=q:w=1.2:g=-3.5,lowpass=f=4600,"
                "acompressor=threshold=-20dB:ratio=2.2:attack=12:release=140,"
                "aecho=0.82:0.55:44|82:0.12|0.06,loudnorm=I=-21:TP=-3.0:LRA=9"
            )
            tmp_out = os.path.join(tmpdir, "norm_" + fname)
            subprocess.run([
                "ffmpeg", "-y", "-loglevel", "error",
                "-i", src_file,
                "-af", af,
                "-ar", str(SAMPLE_RATE), "-ac", "2", "-c:a", "pcm_s16le",
                tmp_out
            ], check=True)
            os.replace(tmp_out, out_wav)


def main():
    import sys
    sfx_only = ("--sfx-only" in sys.argv)
    os.makedirs(OUT_DIR, exist_ok=True)
    if sfx_only:
        print(f"Regenerating upgraded physical-modeling golf, cup & UI SFX WAVs in {OUT_DIR}...")
        generate_sfx_assets()
        print("Upgraded SFX WAVs generated cleanly!")
        return
    tmp_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "audio_tmp")
    os.makedirs(tmp_dir, exist_ok=True)
    print(f"Generating studio 44.1 kHz WAV assets in {OUT_DIR}...")
    generate_intro_theme(tmp_dir)
    print("  [1/6] Generated intro_theme.wav (FluidR3_GM 80s rock band)")
    generate_lounge_bushwood(tmp_dir)
    print("  [2/6] Generated lounge_bushwood.wav (FluidR3_GM country-club jazz quartet)")
    generate_rave_laplaya(tmp_dir)
    print("  [3/6] Generated rave_laplaya.wav (FluidR3_GM Burning Man electronic set)")
    generate_lounge_valkenvania(tmp_dir)
    print("  [4/6] Generated lounge_valkenvania.wav (FluidR3_GM gothic manor waltz)")
    generate_sfx_assets()
    print("  [5/6] Generated golf/action/environmental SFX WAVs")
    generate_voice_quotes()
    print("  [6/6] Generated 14 neural-voice Caddyshack quote WAVs (edge-tts + studio DSP)")
    print("All studio audio assets generated cleanly!")


if __name__ == "__main__":
    main()
