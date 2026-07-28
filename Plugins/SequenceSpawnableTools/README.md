# Sequence Spawnable Tools

This UE5 editor plugin adds **Tools > Sequencer > Sequence Spawnable Converter**.

Open a Level Sequence in Sequencer, launch the converter, then choose which actor bindings should change ownership mode. The tool converts possessable actors to spawnables and can also convert spawnable actors back to possessables. It groups rows by Actor Class, shows each actor binding's current status, supports filtering by actor name or type, can restrict the list to the current Sequencer selection, and can optionally scan nested subsequences.

## Usage

1. Enable the `Sequence Spawnable Tools` plugin in the editor.
2. Open the target Level Sequence in Sequencer.
3. Choose **Tools > Sequencer > Sequence Spawnable Converter**.
4. Use the search box to filter by actor binding name, Actor Class, or sequence path.
5. Toggle **Only current Sequencer selection** if you only want to process selected Sequencer bindings.
6. Toggle **Include subsequences recursively** to scan nested Level Sequence sections.
7. Expand or collapse Actor Class groups, then use each group's **All** or **None** button to quickly select or deselect that class.
8. Review the color-coded status column: orange rows are possessables, and green rows are spawnables.
9. Click **Convert Selected To Spawnable** for possessable rows, or **Convert Selected To Possessable** for spawnable rows.
10. Confirm the warning dialog, then review the completion dialog showing the converted count.
