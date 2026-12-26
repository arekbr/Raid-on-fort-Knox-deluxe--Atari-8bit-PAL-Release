// The four mazes have 20 columns and 18 rows of variable wall data.
// Pack them in row order, least significant bit first, at 45 bytes per maze.

#pragma section(wdata, 0)
#pragma data(wdata)

const char md_maps[4 * 45] = {
#embed "../assets/mazes.bin"
};

#pragma data(data)
