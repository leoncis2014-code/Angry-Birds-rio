// Angry Birds Rio para PS2 - nucleo del juego. Fisica con Box2D; reglas y umbrales del ActionScript original.
#include "game.h"
#include <math.h>
#include <string.h>

static const float PI_F = 3.14159265f;
#ifndef VEL_IT
#define VEL_IT 12
#endif
#ifndef POS_IT
#define POS_IT 6
#endif

struct Listener : b2ContactListener {
    Game* g;
    void BeginContact(b2Contact* c) override { g->onBegin(c->GetFixtureA(), c->GetFixtureB()); }
    void PostSolve(b2Contact* c, const b2ContactImpulse* im) override {
        float imp = im->normalImpulses[0];
        if (imp < 2.f) return;                          // el original ignora impulsos menores a 2
        Obj* a = (Obj*)c->GetFixtureA()->GetBody()->GetUserData().pointer; Obj* b = (Obj*)c->GetFixtureB()->GetBody()->GetUserData().pointer;
        if (a) g->onImpulse(a, imp);
        if (b) g->onImpulse(b, imp);
    }
};

Game::Game() { lis = new Listener(); lis->g = this; }
Game::~Game() { clearWorld(); delete lis; }

void Game::clearWorld() { delete world; world = nullptr; ground = nullptr; }

void Game::makeObj(const LvItem& d) {
    objs.push_back(Obj()); Obj& o = objs.back(); o.kind = d.kind; o.spr = d.spr; o.x = d.x; o.y = d.y; o.angle = d.angle; o.hw = d.hw; o.hh = d.hh;
    b2BodyDef bd; bd.position.Set(d.x / PX, d.y / PX); bd.type = (d.kind == K_STATIC) ? b2_staticBody : b2_dynamicBody; bd.angle = d.angle * PI_F / 180.f;
    if (d.kind == K_BIRD) bd.angularDamping = 1.5f;
    bd.userData.pointer = (uintptr_t)(objs.size() - 1);          // se corrige despues (el vector puede moverse): ver load()
    o.body = world->CreateBody(&bd);
    b2FixtureDef fd; fd.restitution = 0.2f; fd.friction = 0.5f;
    switch (d.kind) {
        case K_BIRD: fd.density = 1.f; fd.filter.groupIndex = -1; break;
        case K_PAGE: fd.density = 0.2f; break;
        case K_CAGE: fd.density = 0.3f; break;
        case K_WOODBOX: fd.density = 0.3f; break;
        case K_WOOD: fd.density = 0.2f; break;
        case K_GLASS: fd.density = 0.5f; break;
        case K_STONE: fd.density = 1.8f; break;
        default: fd.density = 2.f; break;
    }
    if (d.kind == K_BIRD) { b2CircleShape cs; cs.m_radius = d.hw / PX; fd.shape = &cs; o.body->CreateFixture(&fd); }
    else { b2PolygonShape ps; ps.SetAsBox(d.hw / PX, d.hh / PX); fd.shape = &ps; o.body->CreateFixture(&fd); }   // el original usa width/30 como MEDIO ancho
}

void Game::load(int lv) {
    if (lv < 0 || lv >= NUM_LEVELS) lv = 0;
    level = lv; const LvDef& D = LEVELS[lv];
    clearWorld(); objs.clear(); birds.clear(); clones.clear(); dotsNew.clear(); dotsOld.clear();
    world = new b2World(b2Vec2(0.f, 10.f)); world->SetContactListener(lis);
    b2BodyDef gd; gd.position.Set(-100.f / PX, 510.f / PX); ground = world->CreateBody(&gd);
    b2PolygonShape gs; gs.SetAsBox(1800.f / PX, 2.f / PX); b2FixtureDef gf; gf.shape = &gs; gf.density = 2.f; gf.restitution = 0.2f; gf.friction = 0.8f; ground->CreateFixture(&gf);
    objs.reserve(D.count + 24);
    for (int i = 0; i < D.count; i++) makeObj(D.items[i]);
    for (size_t i = 0; i < objs.size(); i++) { objs[i].body->GetUserData().pointer = (uintptr_t)&objs[i]; if (objs[i].kind == K_BIRD) { Bird b; b.obj = (int)i; b.type = (objs[i].spr == SPR_BLUE_BIRD) ? 1 : 0; objs[i].bird = (int)birds.size(); birds.push_back(b); } }
    fp[0] = D.fp[0]; fp[1] = D.fp[1]; bp[0] = D.bp[0]; bp[1] = D.bp[1];
    sling0[0] = fp[0] + (bp[0] - fp[0]) / 2; sling0[1] = fp[1]; pocket[0] = sling0[0]; pocket[1] = sling0[1];
    phase = PH_PLAY; stars = 0; phaseT = 0; cur = -1; cx = 500.f; clock = 0; introDone = false; introT = 0; camTween = -1; overT = checkT = finalT = -1; stillT = 0; pulling = false; pendingSling = -1;
    startToSling(0);                                  // el primer pajaro va a la honda tras 1 s (igual que el original)
}

int Game::birdsLeft() const { int n = 0; for (auto& b : birds) if (!b.gone) n++; return n; }

void Game::startToSling(int bi) {
    if (bi < 0 || bi >= (int)birds.size()) return;
    Bird& b = birds[bi]; Obj& o = objs[b.obj]; cur = bi; b.state = B_TOSLING; b.t = 0;
    b.sx = o.body->GetPosition().x * PX; b.sy = o.body->GetPosition().y * PX;
    o.body->SetEnabled(false);                                       // mientras vuela hacia la honda no choca con nada
}

void Game::onBegin(b2Fixture* a, b2Fixture* b) {                      // primer contacto del pajaro lanzado: deja de volar y pasa a "golpeado"
    Obj* oa = (Obj*)a->GetBody()->GetUserData().pointer; Obj* ob = (Obj*)b->GetBody()->GetUserData().pointer;
    for (Obj* o : { oa, ob }) if (o && o->kind == K_BIRD && o->bird < 0 && o->frame == 1) o->frame = 2;       // pajaros extra del azul
    if (cur < 0 || cur >= (int)birds.size()) return;
    Bird& bd = birds[cur];
    if (bd.state != B_FLYING) return;
    b2Body* bb = objs[bd.obj].body;
    if (a->GetBody() != bb && b->GetBody() != bb) return;
    bd.state = B_HIT; dotsOld.clear();                                // se borra el rastro del tiro anterior
    if (cur + 1 < (int)birds.size()) pendingSling = cur + 1;          // no se puede tocar el cuerpo dentro del callback de fisica
}

bool Game::flyingOrHit() const { for (auto& b : birds) if (b.state == B_FLYING || b.state == B_HIT) return true; return false; }

// el pajaro azul se divide en 3 al tocar en el aire: misma velocidad, angulos -15, 0 y +15 grados (igual que el original)
void Game::doSplit(Bird& b) {
    Obj src = objs[b.obj]; b2Vec2 v = src.body->GetLinearVelocity(); float sp = v.Length(), ang = atan2f(v.y, v.x);
    int mid = b.obj; objs[mid].bird = -1; objs[mid].frame = 1; clones.push_back(mid);          // el cuerpo original queda como pajaro del medio
    for (int k = 0; k < 3; k += 2) {
        LvItem d; d.kind = K_BIRD; d.spr = src.spr; d.x = src.x; d.y = src.y; d.angle = src.angle; d.hw = src.hw; d.hh = src.hh;
        makeObj(d); int idx = (int)objs.size() - 1; Obj& n = objs[idx];
        n.body->GetUserData().pointer = (uintptr_t)&n; n.body->SetTransform(b2Vec2(src.x / PX, src.y / PX), 0.f);
        float a2 = ang - (1 - k) * PI_F / 12.f; n.body->SetLinearVelocity(b2Vec2(sp * cosf(a2), sp * sinf(a2)));
        n.frame = 1; n.bird = -1; clones.push_back(idx);
        if (k == 2) { n.bird = (int)(&b - &birds[0]); b.obj = idx; clones.pop_back(); }          // el de +15 grados es el que sigue la camara
    }
    objs[mid].body->SetLinearVelocity(b2Vec2(sp * cosf(ang), sp * sinf(ang)));
    b.used = true;
}

void Game::onImpulse(Obj* o, float imp) {                              // umbrales de dano del original (impulso normal)
    if (o->broken) return;
    switch (o->kind) {
        case K_PAGE: if (imp > 3) o->broken = true; break;
        case K_CAGE: if (imp > 4) o->broken = true; break;
        case K_WOODBOX: if (o->frame == 0) { if (imp > 12) o->frame = 1; } else if (imp > 8) o->broken = true; break;
        case K_WOOD:    if (o->frame == 0) { if (imp > 8) o->frame = 1; }  else if (imp > 5) o->broken = true; break;
        case K_GLASS:   if (o->frame == 0) { if (imp > 4) o->frame = 1; }  else if (imp > 3) o->broken = true; break;
        case K_STONE:   if (o->frame == 0) { if (imp > 20) o->frame = 1; } else if (imp > 15) o->broken = true; break;
        default: break;
    }
}

void Game::destroyBird(int bi) { Bird& b = birds[bi]; if (b.gone) return; b.gone = true; b.state = B_GONE; Obj& o = objs[b.obj]; o.broken = true; o.visible = false; }

void Game::purge() {                                                   // quita de la fisica lo que se rompio
    for (auto& o : objs) if (o.broken && o.body) { world->DestroyBody(o.body); o.body = nullptr; o.visible = false; }
}

void Game::finish(bool win, int leftBirds) {
    phase = win ? PH_WIN : PH_FAIL; phaseT = 0;
    if (win) { int total = (int)birds.size(); float per = total ? (float)leftBirds / total : 0; stars = per >= 0.66f ? 3 : (per >= 0.3f ? 2 : 1); }   // regla de estrellas del original
}

void Game::evaluate() {                                                // method_31 / method_33 del original
    bool cagesLeft = false, birdsInPlay = false;
    for (auto& o : objs) { if (o.kind == K_CAGE && !o.broken) cagesLeft = true; }
    for (auto& b : birds) if (!b.gone) birdsInPlay = true;
    if (!cagesLeft) { finalT = 1.f + 0.f; finalWin = true; return; }
    if (!birdsInPlay) { finalT = 1.f; finalWin = false; }
}

void Game::tick(const GInput& in) {
    clock += TICK;
    if (phase != PH_PLAY) { phaseT += TICK; return; }
    // ---- introduccion: la camara arranca a la derecha y vuelve a la honda a los 3 s (como el original)
    introT += TICK;
    if (!introDone && introT >= 3.f) { introDone = true; camTween = 0.f; camFrom = cx; }
    if (camTween >= 0.f) { camTween += TICK; float k = camTween / 2.f; if (k >= 1.f) { k = 1.f; camTween = -1.f; } float e = 1.f - (1.f - k) * (1.f - k); cx = camFrom * (1.f - e); }
    // ---- pajaro en viaje hacia la honda: 1 s de espera + 1 s de curva (bezier) con una vuelta completa
    for (size_t i = 0; i < birds.size(); i++) {
        Bird& b = birds[i]; if (b.state != B_TOSLING) continue;
        b.t += TICK; Obj& o = objs[b.obj];
        float k = (b.t - 1.f); float tx = sling0[0], ty = sling0[1];
        if (k <= 0) { o.x = b.sx; o.y = b.sy; }
        else if (k < 1.f) { float u = 1.f - k, cxm = tx - 100.f, cym = ty - 100.f; o.x = u * u * b.sx + 2 * u * k * cxm + k * k * tx; o.y = u * u * b.sy + 2 * u * k * cym + k * k * ty; o.angle = 360.f * k; }
        else { b.state = B_LOADED; o.x = tx; o.y = ty; o.angle = 0; o.body->SetTransform(b2Vec2(tx / PX, ty / PX), 0.f); o.body->SetLinearVelocity(b2Vec2(0, 0)); o.body->SetAngularVelocity(0); }
    }
    // ---- apuntar y lanzar
    Bird* cb = (cur >= 0 && cur < (int)birds.size()) ? &birds[cur] : nullptr;
    if (in.tap && cb && cb->state == B_FLYING && cb->type == 1 && !cb->used) doSplit(*cb);       // habilidad del azul (antes de lanzar, para que el mismo toque no cuente dos veces)
    pulling = false;
    if (cb && cb->state == B_LOADED) {
        float cxs = fp[0] + 20.f, cys = fp[1];                               // centro de la goma (name_51)
        float dist = 0, ang = 0; float px = sling0[0], py = sling0[1];
        if (in.mouseDrag) {                                                  // con el mouse: el bolsillo sigue al puntero (maximo 75 px)
            float dx = in.mx - cxs, dy = in.my - cys; dist = sqrtf(dx * dx + dy * dy);
            if (dist > 2.f) {
                if (dist > 75.f) { dx *= 75.f / dist; dy *= 75.f / dist; dist = 75.f; }
                px = cxs + dx; py = cys + dy;
                float a = atan2f(py - cys, px - cxs) * 180.f / PI_F;
                if (a > 70.f && a < 100.f) { float k = 40.f / dist; if (dist > 40.f) { px = cxs + dx * k; py = cys + dy * k; dist = 40.f; } }
                ang = atan2f(cys - py, cxs - px); pulling = true;
            } else dist = 0;
        } else {
            float m = sqrtf(in.aimX * in.aimX + in.aimY * in.aimY) / 0.8f; if (m > 1.f) m = 1.f;      // la palanca rara vez llega a 1.0: con 80% ya es fuerza maxima
            if (m > 0.15f) {
                float dx = in.aimX / sqrtf(in.aimX * in.aimX + in.aimY * in.aimY), dy = in.aimY / sqrtf(in.aimX * in.aimX + in.aimY * in.aimY);
                dist = 75.f * m; px = cxs - dx * dist; py = cys - dy * dist;
                float a = atan2f(py - cys, px - cxs) * 180.f / PI_F;
                if (a > 70.f && a < 100.f) { dist = 40.f; px = cxs - dx * 40.f; py = cys - dy * 40.f; }   // no se puede estirar hacia abajo del todo
                ang = atan2f(cys - py, cxs - px); pulling = true;
            }
        }
        pocket[0] = px; pocket[1] = py; pullDist = dist; pullAng = ang;
        Obj& o = objs[cb->obj]; float bx = px + 16.f * cosf(ang), by = py + 16.f * sinf(ang);
        if (!pulling) { bx = px; by = py; }
        o.x = bx; o.y = by; o.angle = 0; o.body->SetTransform(b2Vec2(bx / PX, by / PX), 0.f);
        if (in.fire && pulling && dist > 8.f) {
            float power = dist * 0.2f;
            if (cb->type == 1) power *= 0.5f;                                      // el azul sale con la mitad de impulso
            for (int ci : clones) { objs[ci].broken = true; objs[ci].visible = false; }
            clones.clear();
            dotsOld = dotsNew; dotsNew.clear(); pocket[0] = sling0[0]; pocket[1] = sling0[1];
            cb->state = B_FLYING; o.body->SetEnabled(true); o.body->SetTransform(b2Vec2(bx / PX, by / PX), 0.f);
            o.body->ApplyLinearImpulse(b2Vec2(power * cosf(ang), power * sinf(ang)), o.body->GetPosition(), true);
            camTween = -1; introDone = true; stillT = 0; overT = checkT = -1;
        }
    } else { pocket[0] = sling0[0]; pocket[1] = sling0[1]; pullDist = 0; }
    if (in.panDx != 0.f && !pulling && !(cb && cb->state == B_FLYING)) { cx += in.panDx; if (cx < 0) cx = 0; if (cx > 500.f) cx = 500.f; camTween = -1; introDone = true; }
    if (cb && (cb->state == B_LOADED || cb->state == B_TOSLING) && in.pan != 0.f && !pulling) { cx += in.pan * 10.f; if (cx < 0) cx = 0; if (cx > 500.f) cx = 500.f; camTween = -1; introDone = true; }
    // ---- fisica
    world->Step(TICK, VEL_IT, POS_IT);
    purge();
    if (pendingSling >= 0) { startToSling(pendingSling); pendingSling = -1; }
    // sprites de los objetos siguen a sus cuerpos; objetos que se van muy lejos vuelven (como el original)
    for (auto& o : objs) if (o.body && o.kind != K_STATIC && !(o.kind == K_BIRD && o.bird >= 0 && birds[o.bird].state == B_TOSLING)) {
        b2Vec2 p = o.body->GetPosition(); o.x = p.x * PX; o.y = p.y * PX; o.angle = o.body->GetAngle() * 180.f / PI_F;
        if (o.x > 1500.f) o.body->SetLinearVelocity(b2Vec2(-2.f, 0.f));
        if (o.x < -100.f) o.body->SetLinearVelocity(b2Vec2(2.f, 0.f));
    }
    // camara sigue al pajaro mientras vuela y se dibuja el rastro de puntos
    if (cb && cb->state == B_FLYING) {
        Obj& o = objs[cb->obj]; float vx = o.body->GetLinearVelocity().x; cx += vx; if (cx < 0) cx = 0; if (cx > 500.f) cx = 500.f;
        if (dotsNew.empty() || hypotf(o.x - dotsNew.back().x, o.y - dotsNew.back().y) >= 10.f) { Dot d; d.x = o.x; d.y = o.y; d.small = (dotsNew.size() & 1); if (dotsNew.size() < 400) dotsNew.push_back(d); }
    }
    // ---- pajaro quieto o dormido => se destruye (revision cada 1 s como el original)
    stillT += TICK;
    if (stillT >= 1.f) {
        stillT = 0; bool any = false;
        for (size_t k = 0; k < clones.size();) {                          // pajaros extra del azul: quietos si v < 1 despues de chocar
            Obj& o = objs[clones[k]]; bool still = false;
            if (!o.body) still = true; else { b2Vec2 v = o.body->GetLinearVelocity(); still = (fabsf(v.x) < 1.f && fabsf(v.y) < 1.f && o.frame == 2) || !o.body->IsAwake(); }
            if (still) { o.broken = true; o.visible = false; clones.erase(clones.begin() + k); any = true; } else k++;
        }
        for (size_t i = 0; i < birds.size(); i++) {
            Bird& b = birds[i]; if (b.state != B_HIT || !objs[b.obj].body) continue;
            b2Vec2 v = objs[b.obj].body->GetLinearVelocity();
            float lim = b.used ? 1.f : 0.2f;
            if ((fabsf(v.x) < lim && fabsf(v.y) < lim) || !objs[b.obj].body->IsAwake()) { destroyBird((int)i); any = true; }
        }
        if (any && clones.empty() && !flyingOrHit()) overT = 2.f;
    }
    purge();
    if (overT >= 0.f) { overT -= TICK; if (overT < 0.f) { camTween = 0.f; camFrom = cx; checkT = 2.f; } }      // 2 s despues la camara vuelve; 2 s mas y se evalua
    if (checkT >= 0.f) { checkT -= TICK; if (checkT < 0.f) evaluate(); }
    if (finalT >= 0.f) { finalT -= TICK; if (finalT < 0.f) { if (finalWin) { int left = 0; for (auto& b : birds) if (!b.gone) left++; finish(true, left); } else finish(false, 0); finalT = -1; } }
}
