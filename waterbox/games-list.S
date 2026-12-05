/* Odin's list of the games (extern/odin/odin-games.json) in the binary,
 * ended by a zero: chimera_odin_games_json. The core has no folder to
 * read it from. Assembled with -Wa,-I,<extern/odin>. */
#if defined(__ELF__)
	.section .rodata
#endif
	.globl chimera_odin_games_json
chimera_odin_games_json:
	.incbin "odin-games.json"
	.byte 0
#if defined(__ELF__)
	.section .note.GNU-stack,"",@progbits
#endif
