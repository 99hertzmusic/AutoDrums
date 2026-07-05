import math
import wave
import struct

SAMPLE_RATE = 44100
BIT_DEPTH = 2  # 16-bit


def make_sine(frequency, duration_ms, volume=0.8):
    length = int(SAMPLE_RATE * duration_ms / 1000)
    samples = []
    for i in range(length):
        t = i / SAMPLE_RATE
        value = math.sin(2 * math.pi * frequency * t)
        envelope = (1 - (i / length))
        samples.append(int(value * volume * envelope * 32767))
    return samples


def make_noise(duration_ms, volume=0.7):
    import random
    length = int(SAMPLE_RATE * duration_ms / 1000)
    samples = []
    for i in range(length):
        value = random.uniform(-1.0, 1.0)
        envelope = (1 - (i / length))
        samples.append(int(value * volume * envelope * 32767))
    return samples


def mix_samples(base, overlay, offset):
    for i, sample in enumerate(overlay):
        idx = offset + i
        if idx >= len(base):
            break
        mixed = base[idx] + sample
        base[idx] = max(-32768, min(32767, mixed))


def render_pattern(pattern, tempo, length_bars=1):
    beats_per_bar = 4
    sixteenth = 60.0 / tempo / 4
    total_steps = beats_per_bar * 4 * length_bars
    total_samples = int(total_steps * sixteenth * SAMPLE_RATE)
    output = [0] * total_samples

    samples_per_step = int(sixteenth * SAMPLE_RATE)

    for step, hits in enumerate(pattern):
        offset = step * samples_per_step
        if hits.get('kick'):
            mix_samples(output, make_sine(60, 100, volume=0.9), offset)
        if hits.get('snare'):
            mix_samples(output, make_noise(120, volume=0.75), offset)
        if hits.get('hat'):
            mix_samples(output, make_sine(10000, 40, volume=0.4), offset)
        if hits.get('clap'):
            mix_samples(output, make_noise(80, volume=0.8), offset)

    return output


def save_wav(filename, samples):
    with wave.open(filename, 'w') as wf:
        wf.setnchannels(1)
        wf.setsampwidth(BIT_DEPTH)
        wf.setframerate(SAMPLE_RATE)
        data = struct.pack('<' + 'h' * len(samples), *samples)
        wf.writeframes(data)


def house_pattern():
    return [
        {'kick': True, 'hat': True},
        {'hat': True},
        {'hat': True},
        {'hat': True},
        {'kick': True, 'hat': True},
        {'hat': True},
        {'snare': True, 'hat': True},
        {'hat': True},
        {'kick': True, 'hat': True},
        {'hat': True},
        {'hat': True},
        {'hat': True},
        {'kick': True, 'hat': True},
        {'hat': True},
        {'snare': True, 'hat': True},
        {'hat': True},
    ]


def speed_garage_pattern():
    return [
        {'kick': True, 'hat': True},
        {'hat': True},
        {'hat': True, 'clap': True},
        {'hat': True},
        {'kick': True, 'hat': True},
        {'hat': True},
        {'snare': True, 'hat': True},
        {'hat': True},
        {'kick': True},
        {'hat': True},
        {'hat': True, 'clap': True},
        {'hat': True},
        {'kick': True, 'hat': True},
        {'hat': True},
        {'snare': True, 'hat': True},
        {'hat': True},
    ]


def main():
    house = render_pattern(house_pattern(), tempo=125)
    save_wav('house_drum_loop.wav', house)

    speed_garage = render_pattern(speed_garage_pattern(), tempo=138)
    save_wav('speed_garage_drum_loop.wav', speed_garage)

    print('Generated house_drum_loop.wav and speed_garage_drum_loop.wav')


if __name__ == '__main__':
    main()
