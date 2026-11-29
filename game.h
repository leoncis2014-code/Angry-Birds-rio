// Angry Birds Rio para PS2 - nucleo del juego (portable: no usa nada de PS2). Reglas tomadas del ActionScript original.
#pragma once
#include <vector>
#include "box2d/box2d.h"
#include "ab_niveles.h"

static const float PX = 30.f;                 // pixeles por metro (igual que el original)
static const float TICK = 1.f / 30.f;         // el original corre a 30 cuadros por segundo
enum { K_STATIC, K_PAGE, K_WOODBOX, K_WOOD, K_GLASS, K_STONE, K_CAGE, K_BIRD };
enum { B_WAIT, B_TOSLING, B_LOADED, B_FLYING, B_HIT, B_GONE };      // estado de cada pajaro

struct GInput { float aimX = 0, aimY = 0; bool fire = false; float pan = 0;       // palanca (direccion del tiro), X (lanzar), desplazamiento de camara
                bool tap = false;                                                           // toque en el aire: habilidad del pajaro (azul = dividirse)
                bool mouseDrag = false; float mx = 0, my = 0; float panDx = 0; };       // mouse: arrastrando el pajaro hacia (mx,my) en pixeles del escenario; panDx = arrastre de la camara
struct Obj { int kind, spr; float x, y, angle; float hw, hh; b2Body* body = nullptr; int frame = 0; bool broken = false; bool visible = true; int bird = -1; };
struct Bird { int obj; int state = B_WAIT; float t = 0, sx = 0, sy = 0; bool gone = false; int type = 0; bool used = false; };   // type: 0 rojo, 1 azul
struct Dot { float x, y; bool small; };
enum { PH_PLAY, PH_WIN, PH_FAIL };

class Game {
public:
    Game(); ~Game();
    void load(int level);                          // arma el nivel (0 = nivel 1, 1 = nivel 2)
    int level = 0;
    void tick(const GInput& in);                   // un paso de 1/30 s
    // ---- estado para dibujar
    std::vector<Obj> objs; std::vector<Bird> birds; std::vector<Dot> dotsNew, dotsOld;
    std::vector<int> clones;                       // pajaros extra (indices en objs) despues de dividirse un azul
    float cx = 500.f;                              // desplazamiento de la camara en pixeles del escenario (0..500)
    float fp[2], bp[2];                            // puntas de la honda (front / back)
    float pocket[2];                               // posicion del bolsillo de la goma
    float pullDist = 0, pullAng = 0; bool pulling = false;
    int phase = PH_PLAY; int stars = 0; float phaseT = 0;
    int cur = -1;                                  // pajaro actual (indice en birds)
    int birdsLeft() const;
    bool aimReady() const { return cur >= 0 && cur < (int)birds.size() && birds[cur].state == B_LOADED && phase == PH_PLAY; }
    // ---- usado por el detector de choques
    void onBegin(b2Fixture* a, b2Fixture* b); void onImpulse(Obj* o, float imp);
private:
    b2World* world = nullptr; b2Body* ground = nullptr;
    float clock = 0, sling0[2];
    bool introDone = false; float introT = 0;
    float camTween = -1, camFrom = 0;             // regreso de la camara a la honda
    float overT = -1; float checkT = -1; float finalT = -1; bool finalWin = false;
    int pendingSling = -1;                         // el siguiente pajaro se manda a la honda fuera del paso de fisica
    float stillT = 0;                              // temporizador de 1 s que revisa si el pajaro se quedo quieto
    void clearWorld(); void makeObj(const LvItem& d); void loadNext(); void startToSling(int bi);
    void doSplit(Bird& b); bool flyingOrHit() const; void destroyBird(int bi); void purge(); void evaluate(); void finish(bool win, int leftBirds);
    struct Listener* lis = nullptr;
};
