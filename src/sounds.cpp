#include "sounds.h"

#include <QCoreApplication>
#include <QSoundEffect>
#include <QUrl>

namespace {
Sounds::Player s_player;
QSoundEffect *s_effects[2] = {};

QSoundEffect *effect(Sounds::Event event) {
    QSoundEffect *&effect = s_effects[int(event)];
    if (!effect) {
        effect = new QSoundEffect(qApp);
        effect->setSource(QUrl("qrc" + Sounds::file(event)));
        // A notice, not music: quieter than the desktop's full volume.
        effect->setVolume(0.6f);
    }
    return effect;
}
} // namespace

namespace Sounds {

QString file(Event event) {
    return event == Event::Done ? QStringLiteral(":/sounds/done.wav") : QStringLiteral(":/sounds/problem.wav");
}

void prepare() {
    if (s_player)
        return;
    effect(Event::Done);
    effect(Event::Problem);
}

void play(Event event) {
    if (s_player)
        s_player(event);
    else
        effect(event)->play();
}

void setPlayer(Player player) {
    s_player = std::move(player);
}

} // namespace Sounds
