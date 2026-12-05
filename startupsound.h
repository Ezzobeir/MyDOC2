#ifndef STARTUPSOUND_H
#define STARTUPSOUND_H

// Son joué à l'ouverture de l'application (Windows uniquement, silencieux ailleurs).
//
// cabinet.ini, section [Cabinet] :
//   Son=non                  coupe le son
//   Son=C:/chemin/son.wav    joue ce fichier
//   absent                   joue un court carillon intégré
namespace StartupSound {

void play();

}

#endif // STARTUPSOUND_H
