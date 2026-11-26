// Polski: the Fort4all texts. Draft translation; corrections welcome.
import type { Translation } from "../..";
import type { fort4all as En } from "../../en/fort4all";

export const fort4all = {
  // the event page's cells
  "f4a.cell.players": "Gracze",
  "f4a.cell.draft": "Draft",

  // the acts
  "f4a.act.signUp": "Zapisz się",
  "f4a.act.viewPlayers": "Zobacz graczy",
  "f4a.act.watchDraft": "Oglądaj draft",
  "f4a.act.makePick": "Wybierz gracza",

  // the hero's line: where I stand
  "f4a.me.in": "Masz numer {n}. Grasz, jeśli lista się nie zmieni.",
  "f4a.me.reserve": "Masz numer {n} i jesteś w rezerwie. Więcej zapisów może utworzyć jeszcze jedną drużynę.",
  "f4a.me.closed": "Zapisy są zamknięte.",
  "f4a.me.checkInSay": "Masz numer {n}. Zrób check-in, aby zachować miejsce.",
  "f4a.me.checkedInAt": "Zrobiłeś check-in. Masz numer {n}.",
  "f4a.me.checkedIn": "Zrobiłeś check-in.",
  "f4a.me.lateSignUp": "Zapisy są nadal otwarte. Gracz, który zapisze się teraz, ma check-in od razu.",
  "f4a.me.missed": "Nie zrobiłeś check-inu, więc nie grasz w tym wydarzeniu.",
  "f4a.me.ready": "Grasz. Kapitanowie wkrótce wybiorą drużyny.",
  "f4a.me.readyCaptain": "Grasz i jesteś kapitanem. Draft zaczyna się wkrótce.",
  "f4a.me.readyReserve": "Jesteś w rezerwie. Organizator może cię wezwać, jeśli gracz nie przyjdzie.",
  "f4a.me.draftSoon": "Check-in jest zamknięty. Kapitanowie wkrótce wybiorą drużyny.",
  "f4a.me.pickNow": "Twój wybór. Wybierz gracza z puli.",
  "f4a.me.captain": "Jesteś kapitanem.",
  "f4a.me.captainUntil": { one: "Jesteś kapitanem. Twój wybór jest zaraz po tym.", few: "Jesteś kapitanem. Twój wybór nastąpi za {n} wybory.", many: "Jesteś kapitanem. Twój wybór nastąpi za {n} wyborów.", other: "Jesteś kapitanem. Twój wybór nastąpi za {n} wyboru." },
  "f4a.me.picked": "{team} wybrała cię.",
  "f4a.me.inPool": "Jesteś w puli. Kapitan może cię wybrać.",
  "f4a.me.reserveDraft": "Jesteś w rezerwie. Organizator może cię wezwać, jeśli gracz nie przyjdzie.",

  // a rating: the tronstats.gg Fortress ladder rank
  "f4a.rating.none": "Brak rankingu",
  "f4a.rating.rp": "RP",
  "f4a.rating.provisional": "Mecze ustawiające",
  "f4a.rating.byOrganizer": "Ranking ustawił organizator",

  // the team blocks

  // the PLAYERS tab
  "f4a.list.count": { one: "1 zapisany", few: "{n} zapisanych", many: "{n} zapisanych", other: "{n} zapisanych" },
  "f4a.list.empty": "Nikt jeszcze się nie zapisał.",
  "f4a.list.label": "Lista zapisanych",
  "f4a.list.basisAll": "Miejsca idą w kolejności zapisów. Grają tylko pełne drużyny po {size}. Po zamknięciu check-inu liczą się tylko gracze z check-inem.",
  "f4a.list.basisIn": "Check-in jest zamknięty. Liczą się tylko gracze z check-inem, w kolejności zapisów.",
  "f4a.list.locked": "Draft się zaczął. Lista już się nie zmienia.",
  "f4a.group.in": "Miejsca {from}–{to}",
  "f4a.group.reserve": "Rezerwa",
  "f4a.group.missing": { one: "Jeszcze 1 tworzy drużynę", few: "Jeszcze {n} tworzą drużynę", many: "Jeszcze {n} tworzy drużynę", other: "Jeszcze {n} tworzy drużynę" },
  "f4a.group.out": "Bez check-inu",
  "f4a.group.outSay": "Ci gracze nie zrobili check-inu. Nie grają.",
  "f4a.cut.line": "Grają {n}",
  "f4a.cut.none": "Jeszcze nikt nie gra",
  "f4a.cut.reserve": "Gracze poniżej linii to rezerwa.",
  "f4a.open": "Wolne miejsce",
  "f4a.you": "Ty",
  "f4a.captain": "Kapitan",
  "f4a.captain.projectedHint": "Kapitan, gdyby draft zaczął się teraz: najwyższe rankingi wśród graczy, którzy grają.",
  "f4a.checkedIn": "Check-in zrobiony",
  "f4a.notCheckedIn": "Bez check-inu",

  // the hub and the overview
  "f4a.hub.signedUp": { one: "1 zapisany", few: "{n} zapisanych", many: "{n} zapisanych", other: "{n} zapisanych" },
  "f4a.format.draft": "Draft kapitanów: gracze z najwyższym rankingiem są kapitanami. Wybierają swoje drużyny w kolejności węża.",
  "f4a.ov.teamSize": "{size} graczy, bez rezerwowych. Mecz wymaga {min} po każdej stronie.",
  "f4a.ov.how": "Zapisz się sam. Drużyny po {size} wypełniają się w kolejności zapisów.",

  // THAT'S ME
  "f4a.claim.label": "Twoje imię na liście",
  "f4a.claim.title": "Organizator wpisał {name} na listę pod numerem {n}.",
  "f4a.claim.say": "Jeśli to ty, zajmij to miejsce. Zachowasz jego numer na liście.",
  "f4a.claim.act": "To ja",

  // the sign-up sheet
  "f4a.sheet.title": "Zapisz się",
  "f4a.sheet.place": "Dostajesz numer {n} na liście.",
  "f4a.sheet.placeLate": "Dostajesz numer {n} na liście i masz check-in od razu.",
  "f4a.sheet.say": "Zapisz się sam. Drużyny po {size} wypełniają się w kolejności zapisów. Gracze z najwyższym rankingiem są kapitanami i wybierają drużyny po check-inie.",
  "f4a.sheet.name": "Nazwa",
  "f4a.sheet.nameHint": "Nazwa, pod którą grasz.",

  // YOUR PLACE
  "f4a.panel.in": "Grasz",
  "f4a.panel.inSay": "Twój numer jest w pełnej drużynie. Późniejszy zapis cię nie przesuwa.",
  "f4a.panel.inLocked": "Draft się zaczął. Bierzesz w nim udział.",
  "f4a.panel.reserve": "Rezerwa",
  "f4a.panel.reserveMore": { one: "Jeszcze 1 zapis tworzy jeszcze jedną drużynę.", few: "Jeszcze {n} zapisy tworzą jeszcze jedną drużynę.", many: "Jeszcze {n} zapisów tworzy jeszcze jedną drużynę.", other: "Jeszcze {n} zapisu tworzy jeszcze jedną drużynę." },
  "f4a.panel.reserveSay": "Organizator może cię wezwać, jeśli gracz nie przyjdzie.",
  "f4a.panel.rating": "Ranking",
  "f4a.panel.captainNow": "Tak, gdyby draft zaczął się teraz",
  "f4a.panel.captainYes": "Tak",
  "f4a.panel.noRating": "Jeszcze brak rankingu. Organizator łączy graczy z tronstats.gg przed draftem.",
  "f4a.panel.picked": "Kapitan {captain} wybrał cię",
  "f4a.panel.open": "Numer {n} jest następny",
  "f4a.panel.openSay": "Zapisz się sam. Drużyny po {size} wypełniają się w kolejności zapisów. Kapitanowie wybierają drużyny po check-inie.",
  "f4a.panel.openLateSay": "Zapisy są nadal otwarte. Gracz, który zapisze się teraz, ma check-in od razu. Drużyny po {size} wypełniają się w kolejności zapisów.",
  "f4a.panel.closedSay": "Zapisy są zamknięte. Kapitanowie wybierają drużyny po check-inie.",
  "f4a.panel.draftSay": "Kapitanowie wybierają drużyny.",
  "f4a.withdraw.act": "Wypisz się",
  "f4a.withdraw.ask": "Wypisać się z listy? Tracisz numer {n}.",
  "f4a.withdraw.yes": "Wypisz mnie",
  "f4a.withdraw.stay": "Zostań na liście",

  // the DRAFT tab before the draft
  "f4a.draft.how": "Jak działa draft",
  "f4a.draft.step1": "Check-in się zamyka. Gracze z check-inem liczą się w kolejności zapisów, w pełnych drużynach po {size}.",
  "f4a.draft.step2": "Gracze z najwyższym rankingiem są kapitanami, po jednym na drużynę.",
  "f4a.draft.step3": "Kapitan z najniższym rankingiem wybiera pierwszy. Każda runda idzie w drugą stronę.",
  "f4a.draft.step4": "Gdy wszystkie drużyny są pełne, mecze zaczynają się jak w Ladle.",
  "f4a.draft.captainsNow": "Kapitanowie teraz",
  "f4a.draft.captainsCount": { one: "1 kapitan", few: "{n} kapitanów", many: "{n} kapitanów", other: "{n} kapitanów" },
  "f4a.draft.firstPick": "Pierwszy wybór",
  "f4a.draft.noCaptains": "Jeszcze brak kapitanów. Drużyna potrzebuje {size} graczy.",
  "f4a.draft.captainsHint": "To się zmienia do zamknięcia check-inu. Organizator może też zmienić kapitana.",
  "f4a.draft.captainsHintClosed": "Check-in jest zamknięty. Organizator zaczyna draft i nadal może zmienić kapitana.",

  // the bar
  "f4a.bar.round": "Runda {n}",
  "f4a.bar.onClock": "Na ruchu",
  "f4a.bar.yourPick": "Twój wybór",
  "f4a.bar.yourPickSay": "Wybierz gracza z puli i potwierdź wybór pod listą.",
  "f4a.bar.picking": "Kapitan {name} wybiera teraz.",
  "f4a.bar.until": { one: "Twój wybór jest następny.", few: "Twój wybór nastąpi za {n} wybory.", many: "Twój wybór nastąpi za {n} wyborów.", other: "Twój wybór nastąpi za {n} wyboru." },
  "f4a.bar.paused": "Draft wstrzymany",
  "f4a.bar.pausedSay": "Organizator wstrzymał draft. Wybory czekają.",
  "f4a.bar.done": "Draft zakończony",
  "f4a.bar.doneSay": "Drużyny są gotowe. Organizator robi teraz terminarz.",
  "f4a.bar.doneSchedule": "Drużyny są gotowe. Zobacz terminarz w zakładkach faz.",
  "f4a.bar.picksMade": "Wybory",
  "f4a.bar.next": "Następny",

  // the board
  "f4a.board.title": "Tablica",
  "f4a.board.count": "{made} z {total} wyborów",
  "f4a.board.round": "Runda",
  "f4a.board.roundN": "R{n}",
  "f4a.board.waits": "Czeka",
  "f4a.board.byOrganizer": "Organizator",
  "f4a.board.auto": "Wybór automatyczny",

  // the pool
  "f4a.pool.title": "Pula",
  "f4a.pool.empty": "W puli nikogo już nie ma.",
  "f4a.pool.pickName": "Wybierz {name}",
  "f4a.pool.pickNone": "Wybierz gracza",
  "f4a.pool.signed": "#{n}",
  "f4a.pool.reserveSay": "Nie wybrany. Organizator może wezwać gracza z rezerwy, jeśli gracz nie przyjdzie.",

  // EDIT TEAM of a drafted team
  "f4a.edit.rosterSay": "Draft ustalił skład. Poproś organizatora o zmianę gracza.",

  // the platform's refusals
  "f4a.err.alreadySignedUp": "Jesteś już na liście.",
  "f4a.err.notYourTurn": "To nie jest teraz twój wybór.",
  "f4a.err.stale": "Wcześniej padł inny wybór. Spójrz na tablicę i wybierz jeszcze raz.",
  "f4a.err.notInPool": "Tego gracza nie ma już w puli. Wybierz innego gracza.",
  "f4a.err.paused": "Draft jest wstrzymany. Poczekaj na organizatora.",
  "f4a.err.draftRoster": "Draft ustalił skład. Poproś organizatora o zmianę gracza.",
  "f4a.bar.last": "{team} wybiera {name}",
  "f4a.board.yourTeam": "Twoja drużyna",
  "f4a.pool.yourTeam": "Twoja drużyna: {names}",
  "f4a.act.signUpNew": "Zapisz się jako nowy gracz",
  "f4a.chip.draftLive": "Draft na żywo",
  "f4a.chip.draftPaused": "Draft wstrzymany",
  "f4a.hero.pick": "Wybór {n} z {total}",
  "f4a.me.playFor": "Grasz dla {team}. Organizator przygotuje teraz harmonogram.",
  "f4a.me.draftDone": "Draft zakończony. Organizator przygotuje teraz harmonogram.",
  "f4a.bar.timeTaken": "Upłynęło",
  "f4a.panel.checkIn": "Zrób check-in, aby grać",
  "f4a.panel.checkInSay": "Zrób check-in przed jego zamknięciem. Inaczej następny gracz z listy zajmie twoje miejsce.",
  "f4a.sheet.onList": "Już na liście z Discorda? Znajdź swoje imię w zakładce GRACZE i naciśnij TO JA. Nie zapisuj się ponownie.",
  "f4a.bar.timeLeft": "Pozostały czas",
  "f4a.bar.autoPick": "Potem platforma wybiera gracza z najwyższym rankingiem w puli.",
  "f4a.ask.mine": "Prośba wysłana: organizator sprawdza",
  "f4a.ask.pending": "Poproszono",
  "f4a.ask.confirm": "Poprosić o {name}? Organizator to sprawdzi.",
  "f4a.ask.send": "Poproś",
  "f4a.ask.cancel": "Anuluj",
  "f4a.ask.hint": "Na liście z Discorda pod innym imieniem? Naciśnij TO JA przy swoim imieniu. Organizator to sprawdzi.",
  "f4a.ask.panelTitle": "Czeka na organizatora",
  "f4a.ask.panelSay": "Poprosiłeś o miejsce {name}. Organizator to sprawdzi.",
  "f4a.ask.takeBack": "Cofnij",
  "f4a.ask.heroSay": "Poprosiłeś o numer {n} ({name}). Organizator to sprawdzi.",
  "f4a.err.claimPending": "Inny gracz poprosił o to miejsce wcześniej. Organizator decyduje.",
  "f4a.err.claimRequestOpen": "Już poprosiłeś o inne miejsce. Najpierw cofnij tę prośbę.",
  "f4a.err.noClaimRequest": "Nie ma prośby do cofnięcia.",
  "f4a.match.gameScore": "Gra {n}: {score}",
  "f4a.match.games": "{n} gry do {limit}"
} satisfies Translation<typeof En>;
