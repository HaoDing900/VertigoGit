# City Pop Remix Prototype

## Sources and musical analysis
Used the requested Main version found beside the supplied Intensity 1 and Cut 30 variants. Neither variant was spliced into the arrangement. Inputs remain unchanged.
Main duration: 88.902792 seconds. Vocal source: 28 seconds.
Tempo estimates: main 136.00 BPM; vocal 105.47 BPM. These are onset-based estimates, with possible half/double-time ambiguity; main grid confidence is moderate, vocal confidence low-to-moderate. Beat positions and onsets are in Analysis.json. The detected beats are not verified bar downbeats.
Main key candidates: [[0.7163384743616962, 'G major'], [0.6823030652486312, 'G minor'], [0.6027066068701766, 'D major']]. Vocal candidates: [[0.4719817645070956, 'G minor'], [0.4518487505995683, 'G major'], [0.4462689612192742, 'D major']]. Scores are chroma/profile correlations, NOT probability estimates. Main major/minor confidence is low; vocal key confidence very low. Accompaniment affects both estimates. No pitch correction was applied.
Whole-track synchronization would require approximately 1.29x vocal playback speed. Instead, short hooks retain original speed and pitch and start on detected instrumental beats.

## Arrangement and processing
18 hook placements from five source windows, with sparse intro accents, recurring main-section calls, an exposed phrase in a brief level-reduced break at 51.59–58.70s, and denser final responses. Instrumental melody, timing, and duration are preserved. No additional instruments were added. The foundation remains electronic; this is a restrained stylistic treatment rather than a full band recreation.
Sample selection uses sustained foreground energy near source onsets. These are candidate vocal hooks, not ear-verified phrases or verified female vocals. No lyrics or semantic phrase boundaries were confirmed. Hook_01–05.wav allow easy replacement and audition.
Repetition-based spectral attenuation reduces recurring backing, followed by 240–6800 Hz filtering. This is NOT clean vocal isolation: accompaniment and spectral artifacts remain. Processing uses 18 ms boundary fades, gentle soft peak compression, quiet stereo doubling, beat-related echo, and a short synthetic plate-like decay. No pretrained source separation model was available.
Instrumental base gain: -3 dB. Break reduction: about 4 dB. Shared output gain: 0.000 dB. Peak target at most -2 dBFS for headroom; this is a sample-peak check, not a true-peak or loudness certification. CSV gain is before soft compression, with shared output gain separately listed.

## Premiere workflow
Import Instrumental_Bed.wav and Vocal_Chops.wav at timeline 00:00:00 in a 48 kHz sequence. Together they reconstruct CityPop_Prototype.wav within PCM rounding. Do not overlay Vocal_Chops on the full prototype or vocals will double. The instrumental bed includes the break automation and output gain.
Audition Hook_01–05 first; replace any consonant cuts, instrumental-heavy fragments, or harmonically awkward phrases. CSV gives source in/out, timeline dry-clip bounds, effect-tail bounds, gain, beat index, pitch and timing adjustments. Wet effects are printed in Vocal_Chops; individual hooks are dry after foreground treatment. Suggested first adjustment: lower vocal stem 2–3 dB if backing leakage competes with the melody. Check the break and final response density by ear.

## Verification and limits
All three full-length WAVs were decoded and checked for matching frames, stereo, 48 kHz, PCM 24-bit, finite samples, and no sample clipping; see Verification.json. Analysis and rendering were automated. The result has NOT been auditioned by a human or perceptually listened to by this assistant. Musical quality, phrase meaning, and key compatibility require listening review. No reference-song melody or recording was used.
Reproduce with Remix_Work/build_remix.py and analyze.py; dependencies installed locally under Remix_Work/python_packages (NumPy, SciPy, SoundFile, librosa).
