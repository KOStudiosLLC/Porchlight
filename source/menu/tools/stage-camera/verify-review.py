#!/usr/bin/env python3
"""Decode the exported videos and bind their checksums to the captured runs."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--runs', type=Path, required=True)
    parser.add_argument('--clips', type=Path, required=True)
    args = parser.parse_args()
    plan = json.loads((args.clips / 'segments.json').read_text())
    assert plan and set(plan) <= {'case', 'folder', 'app', 'back', 'card', 'manual', 'mixed'}
    option_file = args.clips / 'options.json'
    options = json.loads(option_file.read_text()) if option_file.exists() else ['today', 'a', 'b']
    assert options[0] == 'today' and len(options) >= 2 and len(set(options)) == len(options)
    sources = {}
    for option in options:
        sources[option] = {}
        for name in ('mixed', 'details-measured'):
            root = args.runs / option / name
            run = json.loads((root / 'run.json').read_text())
            sources[option][name] = {
                'run': str(root.resolve()), 'rom': run['rom'],
                'emulator_sha256': run['emulator']['binary_sha256'],
                'script_sha256': digest(root / 'script.emu'),
                'frames_tsv_sha256': digest(root / 'capture/frames.tsv'),
            }
    clips = {}
    for kind, segments in plan.items():
        frames = sum(end - start for _, start, end in segments)
        height = 428 if kind == 'mixed' else 216
        for suffix in ('1x', '3x', 'slow3x'):
            path = args.clips / f'{kind}-{suffix}.mp4'
            probe = subprocess.run([
                'ffprobe', '-v', 'error', '-count_frames', '-show_streams',
                '-show_format', '-of', 'json', str(path),
            ], check=True, text=True, capture_output=True)
            assert not probe.stderr.strip(), (path.name, probe.stderr)
            metadata = json.loads(probe.stdout)
            video, = [s for s in metadata['streams'] if s['codec_type'] == 'video']
            audio, = [s for s in metadata['streams'] if s['codec_type'] == 'audio']
            scale = 3 if suffix == '3x' else 1
            assert (video['width'], video['height']) == (256 * len(options) * scale, height * scale)
            assert int(video['nb_read_frames']) == frames, path.name
            duration = float(video['duration'])
            expected = frames / 60 * (3 if suffix == 'slow3x' else 1)
            assert abs(duration - expected) < 0.06, (path.name, duration, expected)
            assert int(audio['sample_rate']) == 48000 and audio['channels'] == 2
            clips[path.name] = {
                'sha256': digest(path), 'bytes': path.stat().st_size,
                'width': video['width'], 'height': video['height'],
                'decoded_frames': frames, 'video_seconds': duration,
                'average_frame_rate': video['avg_frame_rate'],
            }
    result = {'sources': sources, 'segments': plan, 'clips': clips}
    (args.clips / 'manifest.json').write_text(json.dumps(result, indent=2) + '\n')
    print(f'PASS {len(clips)} videos fully decoded: dimensions, frame counts, duration, audio, source identities and SHA256 recorded')


if __name__ == '__main__':
    main()
