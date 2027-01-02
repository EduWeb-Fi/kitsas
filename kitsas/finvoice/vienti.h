// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QWidget;
class Tosite;

namespace Finvoice {
struct Laskutiedot;
Laskutiedot laskutiedot(Tosite &tosite);
enum class Muoto { Xml, Zip };
void muokkaaLahettajaa(QWidget *ikkuna);
void vieLasku(QWidget *ikkuna, int tositeId, Muoto muoto);
}
