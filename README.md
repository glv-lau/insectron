# Insectron

# Bullet Hell inspired by touhou and retro games like space invaders, university's project c:

The game uses `Resources/Tr2n.ttf` for its interface. Saved games are stored in
the versioned binary file `partida_guardada.bin`. Existing saves in
`partida_guardada.txt` or `savegame.txt` are imported automatically on first
load. The save contains the initials, score, level, wave, lives, and player
position; loading validates the values and keeps the position within the
screen bounds.
