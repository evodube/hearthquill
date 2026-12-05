"""The print run's sounds, cut from the source recordings in art/sound_src into takes for the plugin's sound bank
(data/SKSE/Plugins/Hearthquill/Sounds: 48 kHz 16-bit mono, as Audio.cpp reads them).

  creak_0..4   the press: dheming, "Wood_Creak_03.wav", freesound.org/s/177778 (CC BY 4.0; credited in CREDITS.md)
  paper_0..3   the sheet: keweldog, "rustling paper", freesound.org/s/181774 (CC0)
  loop_glue    the brush spreading paste, made to loop: Sheyvan, "Handling Mud", freesound.org/s/524949 (CC0)
  snip_0..5, snip_end  the shears: InspectorJ, "Scissors, A", freesound.org/s/347245 (CC BY 4.0; credited in CREDITS.md)
  loop_roller  the ink roller rolled over the type, made to loop; needle_0..1 each stitch pulled through;
  carriage_0..1 the bed run in and out under the platen: generated with ElevenLabs (Dan's account)
  from Kenney's RPG Audio (kenney.nl, CC0), in sound_src/kenney:
    place_0..2   the book block set on the cover (bookPlace)      leather_0..1  folding the cover over (handleSmallLeather)
    hide_0       the hide laid out to cut (dropLeather)           bookclose_0   the bound book done (bookClose)
    coins_0..1   selling, buying (handleCoins)                    flip_0..2     turning pages in the reader (bookFlip)
    bookopen_0   opening a book to read (bookOpen)                click_0       the awl through the last sheet (metalClick)
    latch_0      the frisket and tympan coming down (metalLatch)
    press_0..1   the platen coming down on the sheet (doorClose_3 layered with itself slowed to .7; doorClose_4 slowed to .8)
"""
import os, subprocess, wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'data', 'SKSE', 'Plugins', 'Hearthquill', 'Sounds')

def read(p):
    w = wave.open(p); n = w.getnframes(); c = w.getnchannels(); sw = w.getsampwidth(); r = w.getframerate(); b = w.readframes(n)
    if sw == 3:
        a = np.frombuffer(b, np.uint8).reshape(-1, 3)
        x = a[:, 0].astype(np.int32) | (a[:, 1].astype(np.int32) << 8) | (a[:, 2].astype(np.int32) << 16)
        x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    else:
        x = np.frombuffer(b, np.int16) / 32768.
    return x.reshape(-1, c).mean(1), r

def read_ogg(p):
    raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', p, '-f', 's16le', '-ac', '1', '-ar', '48000', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, '<i2') / 32768., 48000

def env(y):
    return np.convolve(np.abs(y), np.ones(240) / 240, 'same')

def take(x, r, t0, t1, peak=.7, trim=True, hit=None):
    """t0..t1 of x, at 48 kHz. Trimmed so the sound starts at once when played (its lead-in of silence cut to 5 ms);
    hit=s instead starts it s seconds before its loudest moment, for sounds whose point comes late (creaks, the pull)."""
    y = x[int(t0 * r):int(t1 * r)].copy()
    y -= y.mean()
    n = len(y); t = np.arange(int(n * 48000 / r)) * r / 48000.
    y = np.interp(t, np.arange(n), y)                       # to 48 kHz
    if trim:
        e = env(y)
        i = int(np.argmax(e)) - int(hit * 48000) if hit is not None else int(np.argmax(e > e.max() * .12))
        y = y[max(0, i - 240):]
    f = int(.015 * 48000); y[:f] *= np.linspace(0, 1, f); y[-f * 4:] *= np.linspace(1, 0, f * 4)
    return y / max(1e-6, np.abs(y).max()) * peak

def write(name, y):
    w = wave.open(os.path.join(OUT, name + '.wav'), 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes((np.clip(y, -1, 1) * 32767).astype('<i2').tobytes()); w.close()

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    x, r = read(os.path.join(HERE, 'sound_src', 'wood_creak_03_dheming.wav'))
    for i, (a, b) in enumerate(((.8, 1.8), (3.0, 5.1), (12.2, 14.2), (21.7, 23.2), (33.3, 35.6))):
        write(f'creak_{i}', take(x, r, a, b, .75, hit=.12))
    x, r = read(os.path.join(HERE, 'sound_src', 'rustling-paper_keweldog.wav'))
    for i, (a, b) in enumerate(((.3, 1.6), (1.7, 2.6), (2.6, 3.4), (3.4, 4.3))):
        write(f'paper_{i}', take(x, r, a, b, .6, hit=.06))
    for f in os.listdir(OUT):                                   # (earlier snip sets had more takes)
        if f.startswith('snip_'): os.remove(os.path.join(OUT, f))
    x, r = read(os.path.join(HERE, 'sound_src', 'scissors_inspectorj.wav'))   # its first half: single, separate snips
    for i, a in enumerate((.247, 1.093, 2.057, 3.015, 3.853, 4.781)):
        write(f'snip_{i}', take(x, r, a - .05, a + .6, .7, hit=.02))
    write('snip_end', take(x, r, 5.726 - .05, 5.726 + .7, .8, hit=.02))
    x, r = read(os.path.join(HERE, 'sound_src', 'mud_sheyvan.wav'))           # the paste worked about: the busiest stretch, looped
    y = take(x, r, 20.0, 34.5, .6, trim=False)
    xf = int(.5 * 48000)                       # seamless: the tail crossfaded into the head
    y[:xf] = y[:xf] * np.linspace(0, 1, xf) + y[-xf:] * np.linspace(1, 0, xf); y = y[:-xf]
    write('loop_glue', y)
    x, r = read(os.path.join(HERE, 'sound_src', 'roller_elevenlabs.wav'))
    y = take(x, r, 1.3, 10.6, .65, trim=False)
    xf = int(.3 * 48000)
    y[:xf] = y[:xf] * np.linspace(0, 1, xf) + y[-xf:] * np.linspace(1, 0, xf); y = y[:-xf]
    write('loop_roller', y)
    x, r = read(os.path.join(HERE, 'sound_src', 'needle_elevenlabs.wav'))
    write('needle_0', take(x, r, 2.9, 4.3, .65, hit=.08)); write('needle_1', take(x, r, 2.4, 4.0, .6, hit=.15))
    x, r = read(os.path.join(HERE, 'sound_src', 'carriage_elevenlabs.wav'))
    write('carriage_0', take(x, r, .15, 1.45, .6)); write('carriage_1', take(x, r, 1.85, 3.65, .6, hit=.7))   # its knock as the bed comes home
    x, r = read(os.path.join(HERE, 'sound_src', 'awl_elevenlabs.wav'))    # the awl's pierce (ElevenLabs): its two hits
    write('awl_0', take(x, r, .55, .9, .7)); write('awl_1', take(x, r, 1.78, 2.0, .7))
    K = os.path.join(HERE, 'sound_src', 'kenney')
    for out, files, peak in (('place', ['bookPlace1', 'bookPlace2', 'bookPlace3'], .7), ('leather', ['handleSmallLeather', 'handleSmallLeather2'], .6),
                             ('hide', ['dropLeather'], .6), ('bookclose', ['bookClose'], .7), ('coins', ['handleCoins', 'handleCoins2'], .55),
                             ('flip', ['bookFlip1', 'bookFlip2', 'bookFlip3'], .5), ('bookopen', ['bookOpen'], .55), ('click', ['metalClick'], .5),
                             ('latch', ['metalLatch'], .45)):
        for i, f in enumerate(files):
            x, r = read_ogg(os.path.join(K, f + '.ogg'))
            write(f'{out}_{i}', take(x, r, 0, len(x) / r, peak))
    def slow(y, p):                                          # pitched down, as a slower playback would
        return np.interp(np.arange(0, len(y) - 1, p), np.arange(len(y)), y)
    x, _ = read_ogg(os.path.join(K, 'doorClose_3.ogg')); x = x / np.abs(x).max()
    s = slow(x, .7); s = s[max(0, int(np.argmax(env(s))) - int(np.argmax(env(x)))):]   # the slowed layer's hit on the first's
    y = np.zeros(max(len(s), len(x))); y[:len(x)] += x; y[:len(s)] += s * .6
    write('press_0', take(y, 48000, 0, len(y) / 48000, .8, hit=.02))   # the thud, not the latch before it, on the beat
    x, _ = read_ogg(os.path.join(K, 'doorClose_4.ogg'))
    y = slow(x, .8); write('press_1', take(y, 48000, 0, len(y) / 48000, .8, hit=.02))
    print(sorted(os.listdir(OUT)))
