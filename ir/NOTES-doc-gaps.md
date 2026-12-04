# Gaps in docs/ir/o2i-ir-v1.md

Reference: orthography2ipa commit `ba5ef2a1d7049e7b38e799b8875a4fd12abc44e0`.
Each item names the section, the fact that the document does not give, and
what `interpreter.lua` and `interpreter.py` do. The C++ interpreter follows
the code.

1. **3.12, 3.13: the linking tie.** The document does not say that S14
   removes the space after U+203F UNDERTIE. The code replaces every
   "U+203F U+0020" with U+203F after the dialect program and before the
   final NFC.

2. **3.12: geminate collapse bits.** The document says that the collapse
   keeps runs of `ipa_vowel`, length marks and space. The code tests the
   char bits `vowel_ipa_set`, `length` and `whitespace`, not `ipa_vowel`.

3. **3.2, 3.3: casefold values of more than one codepoint.** The document
   says that the trie reads `casefold(c)`. It does not say what happens when
   `char_maps.casefold` maps a char to two or more codepoints. The code stops
   the trie walk at that char (`_longest_match`, `_match_transparent`). The
   token-to-syllable map (`_map_tokens_to_syllables`) keeps the original char
   when `plain_lower` gives two or more codepoints.

4. **8.1, 8.3: the refusal text.** The document says that the error names
   the primitive and both version numbers. It does not give the text for a
   primitive name that the interpreter does not know, or the order in which
   the interpreter checks the names. The code checks the names in sorted
   order and writes `unsupported primitive version: NAME needs V, this
   interpreter has W`, with `nil` (Lua) or `None` (Python) for W when the
   name is unknown. The C++ interpreter writes `nil`.

5. **2.2: unknown fields and extra predicate arguments.** The document says
   that an absent object field reads as empty. It does not say that the
   decoder refuses an object field outside the layout (`unknown IR field
   NAME`) and a predicate operator outside the tables (`unknown predicate
   node OP`), or that it drops predicate arguments past the declared arity.
   The code does all three. A JSON `null` field reads as absent.

6. **5, primitive 2: the template shape.** The document says that a
   template holds literals and groups. It does not give the node shapes:
   `["lit", s]` for a literal (a string index in the canonical form) and
   `[kind, n]` for group n, where any kind other than `lit` is a group
   reference. A group that did not take part adds nothing. Group 0 is never
   set by the matcher, so a reference to group 0 adds nothing.

7. **8.5, 9.3: the dropped-character report.** The document names the report
   (`unmapped`, `on_unmapped`) but does not give its value. The code runs
   S1 and NFC on the text, tokenises it, and returns, in text order, the
   grapheme of each UNKNOWN token as one item and each char of each DIGIT
   token as one item.

8. **8.4: `syllabify_text` modes.** The document describes the
   `syllable_text` vectors but not the `mode` argument. The code accepts
   `written` (the default: it applies `syllable.written_split` and
   `syllable.written_join`) and `phonological` (it does not), and raises
   `syllabify_text: unknown mode '<mode>'` for any other value.

9. **3.8 (written syllable division, `_cut_written_syllables`): no end
   after a stand-in.** When no syllable end of the probe lies after a
   stand-in offset, the Python reference raises the builtin error
   `min() arg is an empty sequence`, and the Lua port raises the same text.
   The document does not say whether this case can occur or what an
   interpreter must do. The C++ interpreter raises the same text.

10. **3.7 (`split_with_diphthongs`): the onset-grapheme glue slice.** The
    test compares `lower(onset[len(onset) - len(g) + 1:])` with `g[:-1]`.
    When `g` is longer than the onset, the start index is negative and
    Python reads it from the end of the onset. The document does not give
    this index rule. The C++ interpreter uses Python slice rules.

11. **2.4, 3.3.5: entry bit width.** The entry bit table of the vectors has
    51 names, so an entry bit value needs more than 32 bits. Section 2.1
    gives the integer range (`±(2^53-1)`); it does not say that a port must
    hold `bits` in a 64-bit integer. The C++ interpreter uses `uint64_t`.

12. **4: the Unicode table of the interpreter.** Section 4 says that an
    interpreter needs no Unicode database: `chars.ranges` and `char_maps`
    hold every Unicode fact. `orthography2ipa/ir/unidata.json` is read only
    by the compiler (`compiler.py`, `cache.py`). The interpreter reads no
    other Unicode source.
