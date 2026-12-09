#include <iostream>
#include <string>
#include <sys/select.h>

class Scene;

class Player {
private:
    int hp;
    int gold;
    int equip;
    int x;
    int y;
    
    friend class Scene;

public:
    Player(int hp, int gold, int equip, int x, int y) : 
        hp(hp), gold(gold), equip(equip), x(x), y(y) {}
};

class Scene{
private:
   
public:
    void pick_Up_Gold(Player &player, int gold);
    void pick_Up_Equip(Player &player, int equip);

    void mosterAttact(Player &player) {
        player.hp -= 10;
    }
};

int main(void) {


    return 0;
}
