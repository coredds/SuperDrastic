# December upstream fixes

Validate the small upstream changes in isolation before considering a release. Keep the existing device integration (e67b15b) and SuperDrastic release (38ddea84) as separate baselines; their surrounding code and licenses differ. The foundation branch lacks the earlier December player fixes. Use local branches only.

1. Check DSiWare selection (#30), DSi title region fallback (#31), and format-8 palette handling (#33). Reproduce the CPU governor test's early step up. Preserve the production governor and the checks for a remembered strike.
2. Compare Gengis depth behavior (#34, #35) with melonDS software rendering and exercise texture sampling (#64, #65) with ordinary, mirrored and magnified textures. Keep the renderer changes separable so they can be measured or reverted independently.
3. Reproduce melonDS #2816 with a changed Thumb literal, compare JIT with interpreter, and verify both backends before claiming a fix. This does not establish a cause for unrelated freezes.

Prefer the upstream commits with attribution, plus local regression coverage. A combined change on foundation would be easier to build once but harder to ship or bisect. Exclude archive startup work, hardware deployment, publishing and changes to user saves. Record missing hardware and game coverage separately from automated tests.
