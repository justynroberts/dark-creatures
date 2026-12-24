#!/usr/bin/env python3
"""Generates core/Presets.h from the patch list below.

Add a patch: append to PATCHES, then run  python3 tools/make_presets.py --calibrate
(--calibrate renders every patch and sets its volume so they all sit at a similar loudness).
Anything a patch does not mention stays at its default from core/Params.h.
"""
import json, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVELS = os.path.join(ROOT, "tools", "patch_levels.json")

def fx(**on):  # helper: switch effects on/off by name
    return {k + "On": 1.0 if v else 0.0 for k, v in on.items()}

P = lambda name, cat, **kw: (name, cat, kw)

PATCHES = [
    P("Init", "Keys"),

    # ------------------------------------------------------------------ keys
    P("Dust Keys", "Keys", oscMix=0.1, fmIndex=1.2, fmFeedback=0.1, envIndex=2.0, cutoff=2400, reso=0.2, envCutoff=0.25,
      tCutoff=0.5, ampA=0.004, ampD=1.6, ampS=0.25, ampR=0.5, modD=0.5, modS=0.1, driveAmt=0.25, toneHigh=6000,
      wobbleDepth=0.3, noiseHiss=0.2, noiseCrackle=0.25, **fx(noise=1)),
    P("Tine Machine", "Keys", oscMix=0.0, fmRatio=7.0, fmIndex=0.5, fmFeedback=0.0, envIndex=1.5, modD=0.15, modS=0.05,
      cutoff=5000, reso=0.15, envCutoff=0.1, tCutoff=0.3, tIndex=0.3, ampD=1.8, ampS=0.2, ampR=0.6, chorusMix=0.3, **fx(chorus=1)),
    P("Attic Piano", "Keys", oscMix=0.25, fmRatio=2.0, fmIndex=0.8, envIndex=1.8, cutoff=1500, envCutoff=0.35, ampD=1.2,
      ampS=0.1, ampR=0.4, crushBits=9, crushRate=14000, wobbleDepth=0.45, wobbleFlutter=0.4, toneLow=180, toneHigh=4200, **fx(crush=1)),
    P("Wurly Nap", "Keys", oscMix=0.05, fmIndex=2.2, fmFeedback=0.45, envIndex=1.0, cutoff=1800, reso=0.3, tIndex=0.4,
      tCutoff=0.3, lfoRate=5.5, lfoTangent=0.4, driveAmt=0.35, ampD=1.4, ampS=0.4),
    P("Glass Tangent", "Keys", body=0.5, tIndex=1.0, tCutoff=0.2, fmRatio=3.5, fmIndex=1.0, oscMix=0.0, cutoff=6000,
      ampD=2.0, ampS=0.0, ampR=1.2, reverbMix=0.35, reverbSize=0.7, delayMix=0.2, **fx(delay=1)),
    P("Toy Box", "Keys", oscMix=0.0, fmRatio=4.0, fmIndex=0.7, modD=0.2, modS=0.0, envIndex=2.5, cutoff=7000, ampA=0.002,
      ampD=0.5, ampS=0.0, ampR=0.3, crushBits=8, crushRate=9000, reverbMix=0.25, **fx(crush=1)),
    P("Sunday Organ", "Keys", oscMix=0.0, fmRatio=2.0, fmIndex=0.9, fmFeedback=0.6, envIndex=0.0, ampA=0.01, ampD=0.1,
      ampS=1.0, ampR=0.08, cutoff=2600, envCutoff=0.0, tFeedback=0.4, tCutoff=0.2, chorusDepth=0.5, chorusRate=0.8, chorusMix=0.5,
      driveAmt=0.3, **fx(chorus=1)),
    P("Felt Hammer", "Keys", oscMix=0.15, fmIndex=0.6, envIndex=1.2, cutoff=900, envCutoff=0.45, reso=0.15, ampD=1.4,
      ampS=0.15, tCutoff=0.8, toneHigh=3800, noiseHiss=0.3, noiseCrackle=0.1, **fx(noise=1)),

    # ------------------------------------------------------------------ pads
    P("Dusk Pad", "Pads", oscMix=0.7, cutoff=900, reso=0.3, envCutoff=0.1, ampA=0.9, ampD=2.0, ampS=0.8, ampR=2.2,
      lfoRate=0.15, lfoCutoff=0.25, tCutoff=0.7, reverbMix=0.4, reverbSize=0.8, **fx(chorus=1)),
    P("VHS Strings", "Pads", oscMix=1.0, cutoff=1700, reso=0.2, envCutoff=0.05, ampA=0.5, ampS=0.9, ampR=1.2, tCutoff=0.3,
      chorusDepth=0.7, chorusMix=0.6, wobbleDepth=0.55, wobbleFlutter=0.5, toneHigh=5000, driveAmt=0.2, **fx(chorus=1)),
    P("Tangent Choir", "Pads", body=0.2, tCutoff=1.4, tReso=0.8, oscMix=0.8, cutoff=1100, reso=0.65, keyTrack=0.8,
      envCutoff=0.05, ampA=0.6, ampS=0.9, ampR=1.5, lfoRate=0.2, lfoCutoff=0.2, reverbMix=0.45),
    P("Warm Bath", "Pads", oscMix=0.5, fmIndex=0.6, cutoff=600, reso=0.2, envCutoff=0.1, ampA=1.5, ampS=0.9, ampR=3.0,
      tCutoff=0.4, reverbSize=0.85, reverbMix=0.5, reverbDamp=0.7),
    P("Night Bus", "Pads", oscMix=0.6, fmRatio=2.0, fmIndex=1.0, fmFeedback=0.3, cutoff=1300, lfoRate=0.3, lfoTangent=0.5,
      tIndex=0.6, tCutoff=0.3, ampA=0.8, ampS=0.85, ampR=2.0, phaserRate=0.12, phaserDepth=0.7, phaserMix=0.5,
      delayMix=0.2, delayTime=520, **fx(phaser=1, delay=1)),
    P("Faded Photo", "Pads", oscMix=0.85, cutoff=750, reso=0.45, envCutoff=0.2, modA=1.5, modD=3.0, modS=0.5, ampA=1.2,
      ampS=0.85, ampR=2.5, crushBits=11, crushRate=11000, wobbleDepth=0.6, noiseHiss=0.4, noiseCrackle=0.5, toneHigh=3600,
      **fx(crush=1, noise=1)),
    P("Hollow Sky", "Pads", body=0.0, tReso=1.6, tCutoff=0.6, oscMix=1.0, cutoff=1500, reso=0.7, envCutoff=0.0, ampA=1.0,
      ampS=1.0, ampR=2.5, reverbMix=0.5, **fx(chorus=1)),
    P("Slow Tide", "Pads", oscMix=0.4, fmRatio=0.5, fmIndex=1.4, fmFeedback=0.5, cutoff=1000, lfoRate=0.08, lfoCutoff=0.5,
      ampA=2.0, ampS=0.9, ampR=3.5, tFeedback=0.5, tCutoff=0.3, reverbMix=0.45),

    # ------------------------------------------------------------------ bass
    P("Sub Nap", "Bass", oscMix=0.0, fmIndex=0.3, fmFeedback=0.0, envIndex=0.6, cutoff=500, reso=0.1, keyTrack=0.2,
      ampA=0.004, ampD=0.5, ampS=0.8, ampR=0.15, tCutoff=0.0, driveAmt=0.3, width=0.3, **fx(wobble=0, reverb=0, tone=0)),
    P("Tape Bass", "Bass", oscMix=0.8, cutoff=420, reso=0.35, envCutoff=0.45, modD=0.25, modS=0.0, ampD=0.4, ampS=0.6,
      ampR=0.12, driveAmt=0.45, wobbleDepth=0.2, tCutoff=0.3, width=0.4, **fx(reverb=0)),
    P("Rubber Tangent", "Bass", oscMix=0.6, cutoff=350, reso=0.6, envCutoff=0.5, modD=0.18, modS=0.0, tReso=0.8, tCutoff=0.5,
      body=0.8, ampS=0.5, ampR=0.1, width=0.3, **fx(reverb=0)),
    P("FM Thump", "Bass", oscMix=0.0, fmRatio=0.5, fmIndex=2.5, fmFeedback=0.2, envIndex=3.0, modD=0.12, modS=0.0,
      cutoff=1200, ampD=0.35, ampS=0.4, ampR=0.1, driveAmt=0.35, tCutoff=0.2, width=0.4, **fx(reverb=0)),
    P("Gritty Low", "Bass", oscMix=0.5, fmIndex=2.0, fmFeedback=0.8, cutoff=600, reso=0.4, tFeedback=0.7, tCutoff=0.2,
      driveAmt=0.6, driveTone=0.4, crushBits=9, crushRate=10000, width=0.5, ampS=0.7, ampR=0.15, **fx(reverb=0, crush=1)),
    P("Round Upright", "Bass", oscMix=0.1, fmIndex=0.8, envIndex=1.5, modD=0.2, cutoff=800, envCutoff=0.3, ampA=0.003,
      ampD=0.7, ampS=0.2, ampR=0.2, tCutoff=0.4, toneLow=40, toneHigh=3000, reverbMix=0.1, width=0.5),

    # ------------------------------------------------------------------ leads
    P("Wobbly Whistle", "Leads", oscMix=0.0, fmIndex=0.3, envIndex=0.2, cutoff=3000, ampA=0.04, ampS=0.9, ampR=0.3,
      lfoRate=5.0, lfoCutoff=0.1, drift=0.7, wobbleDepth=0.6, delayMix=0.3, reverbMix=0.25, tCutoff=0.2, **fx(delay=1)),
    P("Cassette Lead", "Leads", oscMix=1.0, cutoff=2200, reso=0.5, envCutoff=0.3, tReso=0.6, tCutoff=0.3, ampA=0.01,
      ampS=0.8, ampR=0.25, driveAmt=0.4, chorusMix=0.3, delayTime=330, delayFeedback=0.4, delayMix=0.25, **fx(chorus=1, delay=1)),
    P("Tangent Talker", "Leads", body=0.3, tCutoff=1.6, oscMix=0.9, cutoff=700, reso=0.6, envCutoff=0.6, modA=0.05,
      modD=0.6, modS=0.3, lfoRate=3.0, lfoCutoff=0.3, ampA=0.01, ampS=0.8, ampR=0.2, **fx(delay=1)),
    P("Bell Pepper", "Leads", oscMix=0.0, fmRatio=3.5, fmIndex=2.0, envIndex=2.0, modD=0.4, tIndex=0.8, tCutoff=0.2,
      cutoff=6000, ampD=1.2, ampS=0.2, ampR=0.6, reverbMix=0.3, delayMix=0.2, **fx(delay=1)),
    P("Lazy Saw", "Leads", oscMix=1.0, cutoff=1400, reso=0.3, keyTrack=0.7, ampA=0.08, ampS=0.85, ampR=0.4, drift=0.8,
      wobbleDepth=0.5, phaserMix=0.35, reverbMix=0.2, **fx(phaser=1)),
    P("Thin Air", "Leads", body=0.0, tIndex=1.5, tCutoff=0.3, oscMix=0.0, fmRatio=2.0, fmIndex=1.5, cutoff=5000, ampA=0.02,
      ampS=0.8, ampR=0.4, reverbMix=0.3, **fx(chorus=1, delay=1)),

    # ------------------------------------------------------------------ plucks
    P("Kalimba Tape", "Plucks", oscMix=0.0, fmRatio=5.4, fmIndex=1.0, envIndex=2.0, modD=0.08, modS=0.0, cutoff=4000,
      ampA=0.002, ampD=0.7, ampS=0.0, ampR=0.5, wobbleDepth=0.4, reverbMix=0.3, delayMix=0.2, tCutoff=0.3, **fx(delay=1)),
    P("Nylon Dust", "Plucks", oscMix=0.6, cutoff=700, reso=0.2, envCutoff=0.7, modD=0.12, modS=0.0, ampD=0.6, ampS=0.0,
      ampR=0.4, tCutoff=0.9, noiseCrackle=0.3, noiseHiss=0.15, **fx(noise=1)),
    P("Marimba Nap", "Plucks", oscMix=0.0, fmRatio=4.0, fmIndex=0.6, envIndex=1.5, modD=0.05, modS=0.0, cutoff=2500,
      ampA=0.002, ampD=0.45, ampS=0.0, ampR=0.3, toneHigh=4500, reverbMix=0.25, tCutoff=0.3),
    P("Pluck Tangent", "Plucks", body=0.5, tCutoff=1.2, tReso=0.5, oscMix=0.8, cutoff=500, reso=0.5, envCutoff=0.8,
      modD=0.15, modS=0.0, ampD=0.5, ampS=0.0, ampR=0.35, delayTime=285, delayFeedback=0.45, delayMix=0.3, **fx(delay=1)),
    P("Music Box", "Plucks", oscMix=0.0, fmRatio=7.0, fmIndex=0.9, envIndex=1.2, modD=0.3, cutoff=9000, ampA=0.002,
      ampD=1.5, ampS=0.0, ampR=1.0, crushBits=10, crushRate=16000, reverbMix=0.4, reverbSize=0.7, wobbleDepth=0.5,
      wobbleFlutter=0.5, tCutoff=0.2, **fx(crush=1)),
    P("Harp Loop", "Plucks", oscMix=0.3, fmRatio=2.0, fmIndex=0.8, envIndex=1.0, modD=0.2, cutoff=1800, envCutoff=0.5,
      ampD=1.0, ampS=0.0, ampR=0.8, chorusMix=0.3, reverbMix=0.35, **fx(chorus=1, delay=1)),

    # ------------------------------------------------------------------ textures
    P("Rain On Tape", "Textures", oscMix=1.0, cutoff=500, reso=0.7, lfoRate=0.3, lfoCutoff=0.6, body=0.2, tReso=1.2,
      tCutoff=0.3, ampA=1.5, ampS=0.9, ampR=3.0, reverbMix=0.5, wobbleDepth=0.8, noiseHiss=0.7, noiseCrackle=0.9, **fx(noise=1)),
    P("Broken Radio", "Textures", oscMix=0.5, fmIndex=3.0, fmFeedback=0.9, tFeedback=1.0, tCutoff=0.2, lfoRate=7.0,
      lfoTangent=0.8, crushBits=6, crushRate=5000, toneLow=400, toneHigh=2800, driveAmt=0.6, noiseHiss=0.5, noiseCrackle=0.2,
      **fx(crush=1, noise=1)),
    P("Pump Room", "Textures", oscMix=0.8, cutoff=1200, ampA=0.2, ampS=1.0, ampR=0.8, tCutoff=0.6, reverbMix=0.4,
      pumpDepth=0.8, pumpDiv=1, **fx(pump=1, chorus=1)),
    P("Seasick", "Textures", oscMix=0.4, fmIndex=1.2, cutoff=1600, ampA=0.3, ampS=0.85, ampR=1.5, wobbleDepth=1.0,
      wobbleRate=0.4, wobbleFlutter=0.8, chorusDepth=0.8, **fx(chorus=1, phaser=1)),
    P("Metal Shed", "Textures", oscMix=0.0, fmRatio=2.76, fmIndex=4.0, fmFeedback=0.7, envIndex=3.0, tIndex=1.2,
      tFeedback=0.8, tCutoff=0.0, body=0.4, cutoff=5000, ampD=2.0, ampS=0.1, ampR=1.5, reverbSize=0.9, reverbMix=0.5),
    P("Ghost Signal", "Textures", body=0.0, tIndex=-1.2, tFeedback=1.0, tReso=1.0, tCutoff=0.0, oscMix=0.2, fmRatio=1.5,
      fmIndex=2.5, fmFeedback=0.9, cutoff=2500, reso=0.7, lfoRate=0.5, lfoTangent=1.0, ampA=0.8, ampS=0.9, ampR=2.5,
      delayFeedback=0.6, delayMix=0.4, reverbMix=0.5, **fx(delay=1)),

    # ------------------------------------------------------------------ soundscapes (hold a chord and wait)
    P("Tide Dwellers", "Soundscapes", oscMix=0.7, cutoff=700, reso=0.35, envCutoff=0.1, ampA=5, ampD=6, ampS=0.85, ampR=14,
      lfoRate=0.04, lfoCutoff=0.4, tCutoff=0.8, tReso=0.5, roamAmt=0.8, roamRate=0.05, reverbSize=0.95, reverbMix=0.6,
      reverbShimmer=0.4, toneLow=200, **fx(chorus=1)),
    P("Moth Light", "Soundscapes", body=0.15, tIndex=1.0, tCutoff=0.6, oscMix=0.0, fmRatio=3.0, fmIndex=1.2, cutoff=4500,
      ampA=4, ampS=0.9, ampR=16, roamAmt=1.0, roamRate=0.09, reverbSize=1.0, reverbMix=0.65, reverbShimmer=0.7, toneLow=350,
      delayTime=900, delayFeedback=0.55, delayMix=0.25, **fx(delay=1)),
    P("Hollow Deep", "Soundscapes", oscMix=0.5, fmRatio=0.5, fmIndex=1.6, fmFeedback=0.4, cutoff=420, reso=0.5, ampA=7,
      ampS=1.0, ampR=20, lfoRate=0.02, lfoCutoff=0.6, tFeedback=0.7, tReso=0.9, tCutoff=0.2, body=0.6, roamAmt=0.7, roamRate=0.03,
      reverbSize=1.0, reverbMix=0.55, reverbShimmer=0.2, reverbDamp=0.75, wobbleDepth=0.5),
    P("Night Garden", "Soundscapes", oscMix=0.3, fmRatio=2.0, fmIndex=0.9, envIndex=2.0, modA=6, modD=12, modS=0.4,
      cutoff=1500, reso=0.3, ampA=3, ampS=0.85, ampR=12, tIndex=0.7, tCutoff=0.5, roamAmt=0.9, roamRate=0.12, reverbSize=0.92,
      reverbMix=0.55, reverbShimmer=0.5, phaserRate=0.05, phaserMix=0.4, noiseHiss=0.15, noiseCrackle=0.1,
      **fx(chorus=1, phaser=1, noise=1)),
    P("Slow Giants", "Soundscapes", oscMix=1.0, cutoff=300, reso=0.55, keyTrack=0.2, envCutoff=0.5, modA=12, modD=20,
      modS=0.6, ampA=9, ampS=1.0, ampR=25, tReso=1.2, tCutoff=0.4, body=0.5, roamAmt=0.6, roamRate=0.02, lfoRate=0.015,
      lfoCutoff=0.5, reverbSize=1.0, reverbMix=0.6, reverbShimmer=0.3, driveAmt=0.3),
    P("Lantern Fish", "Soundscapes", body=0.0, tCutoff=1.2, tIndex=0.8, oscMix=0.3, fmRatio=5.4, fmIndex=1.4, cutoff=2600,
      reso=0.6, ampA=2.5, ampS=0.8, ampR=15, lfoRate=0.07, lfoTangent=0.7, roamAmt=1.0, roamRate=0.15, reverbSize=0.97,
      reverbMix=0.7, reverbShimmer=0.85, toneLow=400, delayTime=1200, delayFeedback=0.6, delayMix=0.3, **fx(delay=1)),
    P("Fog Choir", "Soundscapes", body=0.1, tCutoff=1.5, tReso=1.0, oscMix=0.9, cutoff=950, reso=0.7, keyTrack=0.9, ampA=4,
      ampS=0.9, ampR=14, lfoRate=0.03, lfoCutoff=0.3, roamAmt=0.8, roamRate=0.06, reverbSize=0.95, reverbMix=0.6,
      reverbShimmer=0.55, chorusDepth=0.6, toneLow=250, **fx(chorus=1)),
    P("Sleeping Machines", "Soundscapes", oscMix=0.2, fmRatio=1.5, fmIndex=2.4, fmFeedback=0.8, cutoff=1100, reso=0.4,
      ampA=6, ampS=0.9, ampR=18, tFeedback=1.0, tIndex=-0.6, tCutoff=0.2, body=0.4, lfoRate=0.09, lfoTangent=0.9, roamAmt=0.9,
      roamRate=0.04, reverbSize=0.98, reverbMix=0.5, reverbShimmer=0.15, crushBits=11, crushRate=12000, wobbleDepth=0.7,
      noiseHiss=0.25, noiseCrackle=0.1, **fx(crush=1, noise=1)),
    P("Bioluminescence", "Soundscapes", oscMix=0.0, fmRatio=7.0, fmIndex=0.6, envIndex=1.5, modA=8, modD=15, cutoff=8000,
      ampA=3, ampS=0.7, ampR=20, tIndex=1.0, tCutoff=0.2, body=0.3, roamAmt=1.0, roamRate=0.2, reverbSize=1.0, reverbMix=0.75,
      reverbShimmer=1.0, toneLow=500, **fx(chorus=1)),
    P("Underglow", "Soundscapes", oscMix=0.6, cutoff=550, reso=0.25, ampA=5, ampS=1.0, ampR=16, tCutoff=0.5, roamAmt=0.5,
      roamRate=0.05, reverbSize=0.9, reverbMix=0.5, reverbShimmer=0.25, pumpDepth=0.3, pumpDiv=0, phaserRate=0.03,
      phaserDepth=0.8, phaserMix=0.5, width=1.5, **fx(pump=1, phaser=1)),
    P("Cathedral Moss", "Soundscapes", oscMix=0.85, fmIndex=0.5, cutoff=1300, reso=0.2, envCutoff=0.15, modA=10, modD=20,
      modS=0.7, ampA=2, ampS=0.9, ampR=22, tCutoff=0.6, tReso=0.4, roamAmt=0.7, roamRate=0.08, reverbSize=1.0, reverbDamp=0.3,
      reverbMix=0.7, reverbShimmer=0.6, toneLow=180),
    P("Far Shore", "Soundscapes", body=0.3, tReso=1.4, tCutoff=0.3, oscMix=1.0, cutoff=1800, reso=0.75, ampA=8, ampS=0.9,
      ampR=25, lfoRate=0.025, lfoCutoff=0.7, roamAmt=1.0, roamRate=0.035, reverbSize=1.0, reverbMix=0.65, reverbShimmer=0.45,
      delayTime=1400, delayFeedback=0.7, delayMix=0.35, wobbleDepth=0.6, noiseHiss=0.2, noiseCrackle=0.0, **fx(delay=1, noise=1)),

    # ------------------------------------------------------------------ tangents (built around the newer tangent controls)
    P("Bloom Field", "Tangents", oscMix=0.2, fmRatio=2.0, fmIndex=0.9, envIndex=1.5, modD=0.3, cutoff=2400, ampA=0.004, ampD=0.9,
      ampS=0.0, ampR=0.8, tCutoff=0.3, reverbSize=0.85, reverbMix=0.6, reverbTan=1.4, reverbShimmer=0.2),
    P("Gated Cathedral", "Tangents", oscMix=0.8, cutoff=1600, reso=0.3, envCutoff=0.4, modD=0.3, ampD=0.6, ampS=0.3, ampR=0.3,
      tCutoff=0.4, reverbSize=0.8, reverbMix=0.6, reverbTan=-1.2, driveAmt=0.3),
    P("Crossover Keys", "Tangents", oscMix=0.1, fmIndex=1.4, envIndex=1.8, modD=0.5, cutoff=2600, ampD=1.5, ampS=0.2,
      ampR=0.5, driveAmt=0.5, driveTone=0.7, driveTan=1.2, tCutoff=0.3),
    P("Warped Glass", "Tangents", oscMix=0.0, fmRatio=3.5, fmIndex=1.0, envIndex=1.5, modD=0.6, cutoff=6000, ampD=2.2,
      ampS=0.1, ampR=1.4, wobbleDepth=0.6, wobbleRate=0.5, wobbleTan=1.3, tIndex=0.4, tCutoff=0.2, reverbMix=0.35, reverbSize=0.75),
    P("Blend Ghost", "Tangents", body=0.0, tBlend=1.5, tCutoff=0.3, oscMix=0.5, fmRatio=2.0, fmIndex=1.5, cutoff=2200, reso=0.4,
      ampA=0.3, ampS=0.9, ampR=1.5, roamAmt=0.6, roamRate=0.1, reverbMix=0.4, reverbSize=0.8, **fx(chorus=1)),
    P("Eight Tangents", "Tangents", body=0.3, tIndex=0.5, tFeedback=0.4, tCutoff=0.6, tReso=0.4, tBlend=0.5, oscMix=0.5,
      fmRatio=1.5, fmIndex=1.6, fmFeedback=0.5, cutoff=1500, reso=0.5, ampA=0.6, ampS=0.9, ampR=2.0, roamAmt=1.0, roamRate=0.12,
      driveAmt=0.35, driveTan=0.6, wobbleDepth=0.5, wobbleTan=0.6, reverbSize=0.9, reverbMix=0.5, reverbTan=0.8),
    P("Tape Halo", "Tangents", oscMix=0.7, cutoff=900, reso=0.3, ampA=2.5, ampS=0.9, ampR=8.0, tCutoff=0.6, wobbleDepth=0.7,
      wobbleRate=0.3, wobbleFlutter=0.5, wobbleTan=1.0, reverbSize=0.95, reverbMix=0.6, reverbTan=1.0, reverbShimmer=0.5,
      roamAmt=0.6, roamRate=0.06, toneLow=220),
    P("Undertow", "Tangents", oscMix=0.6, tBlend=0.6, cutoff=380, reso=0.45, envCutoff=0.5, modD=0.2, modS=0.0, ampD=0.5,
      ampS=0.6, ampR=0.15, driveAmt=0.55, driveTan=-0.8, tCutoff=0.3, width=0.5, **fx(reverb=0)),
]

def param_ids():
    src = open(os.path.join(ROOT, "core", "Params.h")).read()
    enum = re.search(r"enum Param \{(.*?)P_COUNT", src, re.S).group(1)
    enums = re.findall(r"\b(p[A-Z]\w+)", enum)
    ids = re.findall(r'^\s*\{"(\w+)",', src, re.M)
    assert len(enums) == len(ids), (len(enums), len(ids))
    return dict(zip(ids, enums))

def generate(levels):
    ids = param_ids()
    names = [p[0] for p in PATCHES]
    assert len(set(names)) == len(names), "duplicate patch name"
    out = ["// Generated by tools/make_presets.py. Edit that file, not this one.", "#pragma once", '#include "Params.h"', "#include <vector>", "",
           "namespace darkcreatures {", "", "struct PresetValue { int param; float value; };",
           "struct Preset { const char* name; const char* category; std::vector<PresetValue> values; };", "",
           "inline const std::vector<Preset> kPresets = {"]
    for name, cat, kw in PATCHES:
        vals = dict(kw)
        if name in levels: vals["volume"] = levels[name]
        for k in vals: assert k in ids, f"{name}: unknown parameter {k}"
        body = ", ".join(f"{{{ids[k]}, {float(v)!r}f}}" for k, v in vals.items())
        out.append(f'    {{"{name}", "{cat}", {{{body}}}}},')
    out += ["};", "", "} // namespace darkcreatures", ""]
    open(os.path.join(ROOT, "core", "Presets.h"), "w").write("\n".join(out))

def measure():
    exe = "/tmp/darkcreatures_patch_check"
    subprocess.check_call(["g++", "-O2", "-std=c++17", "-I", os.path.join(ROOT, "core"), os.path.join(ROOT, "tools", "patch_check.cpp"), "-o", exe])
    rows = {}
    for line in subprocess.check_output([exe], text=True).splitlines():
        name, peak, rms = line.split("\t")
        rows[name] = (float(peak), float(rms))
    return rows

if __name__ == "__main__":
    levels = json.load(open(LEVELS)) if os.path.exists(LEVELS) else {}
    generate(levels)
    if "--calibrate" in sys.argv:
        import math
        TARGET = 0.10
        for _ in range(4):
            for name, (peak, rms) in measure().items():
                gain = 20 * math.log10(TARGET / max(rms, 1e-5))
                if peak * 10 ** (gain / 20) > 0.85: gain = 20 * math.log10(0.85 / peak)
                levels[name] = round(max(-30.0, min(6.0, levels.get(name, -6.0) + gain)), 1)
            generate(levels)
        json.dump(levels, open(LEVELS, "w"), indent=1, sort_keys=True)
        for name, (peak, rms) in measure().items(): print(f"{name:16s} peak {peak:.2f}  rms {rms:.3f}  volume {levels[name]:+.1f} dB")
    print(f"{len(PATCHES)} patches written to core/Presets.h")
