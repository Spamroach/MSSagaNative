#pragma once

// SUB setup board. Shape data comes from glb_sobiPiece in the US SUB overlay.
// Coordinates identify a copy, even when two copies of an item are equipped.
namespace equipment_grid {
using Byte=unsigned char;
using Word=unsigned short;
constexpr Word empty=0xffff;
struct Cell {
    Word item=empty, x=255, y=255;
    bool same(const Cell& other) const {
        return item==other.item && x==other.x && y==other.y;
    }
};
static_assert(sizeof(Cell)==6);
struct Board {
    Byte cols,rows;
    Cell grid[8][8]{};

    // func_0069C090. For a dragged piece, pass the sprite origin plus (14,14).
    Word screenCell(int x,int y) const {
        if(x<6 || y<90) return empty;
        int col=(x-6)/29,row=(y-90)/29;
        if(col>=cols || row>=rows) return empty;
        return Word(col|(row<<8));
    }

    // func_0069C4D8 and the single-piece overlap check. A null hit pointer
    // requires empty cells. Otherwise report the one displaced piece, if any.
    bool fits(const Byte* shape,int x,int y,Cell* hit=nullptr) const {
        if(x<0 || y<0 || x>=cols || y>=rows || cols>8 || rows>8) return false;
        Cell overlap;
        for(int i=0;i<8;++i) for(int j=0;j<8;++j) if(shape[i]&(128>>j)) {
            if(x+j>=cols || y+i>=rows) return false;
            const auto& cell=grid[y+i][x+j];
            if(cell.item==empty) continue;
            if(!hit || (overlap.item!=empty && !overlap.same(cell))) return false;
            overlap=cell;
        }
        if(hit) *hit=overlap;
        return true;
    }

    // func_0069C138 and func_0069C2A0. Only mutate a validated board.
    bool place(Word item,const Byte* shape,int x,int y) {
        if(item==empty || !fits(shape,x,y)) return false;
        for(int i=0;i<8;++i) for(int j=0;j<8;++j)
            if(shape[i]&(128>>j)) grid[y+i][x+j]={item,Word(x),Word(y)};
        return true;
    }
    Cell take(int x,int y) {
        if(x<0 || y<0 || x>=cols || y>=rows || cols>8 || rows>8) return {};
        Cell picked=grid[y][x];
        if(picked.item!=empty) for(auto& row:grid) for(auto& cell:row)
            if(cell.same(picked)) cell={};
        return picked;
    }
};
}
