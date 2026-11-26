// Deutsch: the Fort4all texts. Draft translation; corrections welcome.
import type { Translation } from "../..";
import type { fort4all as En } from "../../en/fort4all";

export const fort4all = {
  // the event page's cells
  "f4a.cell.players": "Spieler",
  "f4a.cell.draft": "Draft",

  // the acts
  "f4a.act.signUp": "Anmelden",
  "f4a.act.viewPlayers": "Spieler ansehen",
  "f4a.act.watchDraft": "Draft ansehen",
  "f4a.act.makePick": "Wähle deinen Spieler",

  // the hero's line: where I stand
  "f4a.me.in": "Du bist Nummer {n}. Du spielst, wenn die Liste so bleibt.",
  "f4a.me.reserve": "Du bist Nummer {n} und stehst auf der Ersatzbank. Mehr Anmeldungen können ein weiteres Team bilden.",
  "f4a.me.closed": "Die Anmeldung ist geschlossen.",
  "f4a.me.checkInSay": "Du bist Nummer {n}. Check ein, um deinen Platz zu behalten.",
  "f4a.me.checkedInAt": "Du bist eingecheckt. Du bist Nummer {n}.",
  "f4a.me.checkedIn": "Du bist eingecheckt.",
  "f4a.me.lateSignUp": "Die Anmeldung ist noch offen. Wer sich jetzt anmeldet, ist sofort eingecheckt.",
  "f4a.me.missed": "Du hast nicht eingecheckt, deshalb spielst du bei diesem Event nicht.",
  "f4a.me.ready": "Du spielst. Die Kapitäne wählen bald die Teams.",
  "f4a.me.readyCaptain": "Du spielst und bist Kapitän. Der Draft startet bald.",
  "f4a.me.readyReserve": "Du stehst auf der Ersatzbank. Der Organisator kann dich nachrücken lassen, wenn ein Spieler nicht kommt.",
  "f4a.me.draftSoon": "Das Check-in ist geschlossen. Die Kapitäne wählen bald die Teams.",
  "f4a.me.pickNow": "Du bist dran. Wähle einen Spieler aus dem Pool.",
  "f4a.me.captain": "Du bist Kapitän.",
  "f4a.me.captainUntil": { one: "Du bist Kapitän. Du bist direkt nach dieser Wahl dran.", other: "Du bist Kapitän. Du bist in {n} Wahlen dran." },
  "f4a.me.picked": "{team} hat dich gewählt.",
  "f4a.me.inPool": "Du bist im Pool. Ein Kapitän kann dich wählen.",
  "f4a.me.reserveDraft": "Du stehst auf der Ersatzbank. Der Organisator kann dich nachrücken lassen, wenn ein Spieler nicht kommt.",

  // a rating: the tronstats.gg Fortress ladder rank
  "f4a.rating.none": "Keine Wertung",
  "f4a.rating.rp": "RP",
  "f4a.rating.provisional": "Platzierung",
  "f4a.rating.byOrganizer": "Wertung vom Organisator festgelegt",

  // the team blocks

  // the PLAYERS tab
  "f4a.list.count": { one: "1 angemeldet", other: "{n} angemeldet" },
  "f4a.list.empty": "Noch niemand hat sich angemeldet.",
  "f4a.list.label": "Die Anmeldeliste",
  "f4a.list.basisAll": "Die Plätze gehen nach Reihenfolge der Anmeldung. Nur ganze Teams mit je {size} spielen. Nach dem Ende des Check-ins zählen nur eingecheckte Spieler.",
  "f4a.list.basisIn": "Das Check-in ist geschlossen. Nur eingecheckte Spieler zählen, in Reihenfolge der Anmeldung.",
  "f4a.list.locked": "Der Draft hat begonnen. Die Liste ändert sich jetzt nicht mehr.",
  "f4a.group.in": "Plätze {from} bis {to}",
  "f4a.group.reserve": "Ersatzbank",
  "f4a.group.missing": { one: "1 weiterer bildet ein Team", other: "{n} weitere bilden ein Team" },
  "f4a.group.out": "Nicht eingecheckt",
  "f4a.group.outSay": "Diese Spieler haben nicht eingecheckt. Sie spielen nicht.",
  "f4a.cut.line": "{n} spielen",
  "f4a.cut.none": "Noch spielt niemand",
  "f4a.cut.reserve": "Die Spieler unter der Linie sind die Ersatzbank.",
  "f4a.open": "Freier Platz",
  "f4a.you": "Du",
  "f4a.captain": "Kapitän",
  "f4a.captain.projectedHint": "Kapitän, wenn der Draft jetzt startet: die höchsten Wertungen unter den Spielern, die spielen.",
  "f4a.checkedIn": "Eingecheckt",
  "f4a.notCheckedIn": "Nicht eingecheckt",

  // the hub and the overview
  "f4a.hub.signedUp": { one: "1 angemeldet", other: "{n} angemeldet" },
  "f4a.format.draft": "Kapitäns-Draft: Die Spieler mit der höchsten Wertung sind die Kapitäne. Sie wählen ihre Teams im Snake-Verfahren.",
  "f4a.ov.teamSize": "{size} Spieler, keine Ersatzspieler. Ein Match braucht {min} auf jeder Seite.",
  "f4a.ov.how": "Melde dich allein an. Teams mit je {size} füllen sich in Reihenfolge der Anmeldung.",

  // THAT'S ME
  "f4a.claim.label": "Dein Name auf der Liste",
  "f4a.claim.title": "Der Organisator hat {name} als Nummer {n} auf die Liste gesetzt.",
  "f4a.claim.say": "Wenn du das bist, übernimm den Platz. Du behältst seine Nummer in der Liste.",
  "f4a.claim.act": "Das bin ich",

  // the sign-up sheet
  "f4a.sheet.title": "Anmelden",
  "f4a.sheet.place": "Du bekommst Nummer {n} in der Liste.",
  "f4a.sheet.placeLate": "Du bekommst Nummer {n} in der Liste und bist sofort eingecheckt.",
  "f4a.sheet.say": "Melde dich allein an. Teams mit je {size} füllen sich in Reihenfolge der Anmeldung. Die Spieler mit der höchsten Wertung sind die Kapitäne und wählen nach dem Check-in die Teams.",
  "f4a.sheet.name": "Name",
  "f4a.sheet.nameHint": "Der Name, unter dem du spielst.",

  // YOUR PLACE
  "f4a.panel.in": "Du spielst",
  "f4a.panel.inSay": "Deine Nummer liegt in einem vollen Team. Eine spätere Anmeldung verschiebt dich nicht.",
  "f4a.panel.inLocked": "Der Draft hat begonnen. Du bist dabei.",
  "f4a.panel.reserve": "Ersatzbank",
  "f4a.panel.reserveMore": { one: "1 weitere Anmeldung bildet ein weiteres Team.", other: "{n} weitere Anmeldungen bilden ein weiteres Team." },
  "f4a.panel.reserveSay": "Der Organisator kann dich nachrücken lassen, wenn ein Spieler nicht kommt.",
  "f4a.panel.rating": "Wertung",
  "f4a.panel.captainNow": "Ja, wenn der Draft jetzt startet",
  "f4a.panel.captainYes": "Ja",
  "f4a.panel.noRating": "Noch keine Wertung. Der Organisator verknüpft die Spieler vor dem Draft mit tronstats.gg.",
  "f4a.panel.picked": "Kapitän {captain} hat dich gewählt",
  "f4a.panel.open": "Nummer {n} ist als Nächstes dran",
  "f4a.panel.openSay": "Melde dich allein an. Teams mit je {size} füllen sich in Reihenfolge der Anmeldung. Die Kapitäne wählen die Teams nach dem Check-in.",
  "f4a.panel.openLateSay": "Die Anmeldung ist noch offen. Wer sich jetzt anmeldet, ist sofort eingecheckt. Teams mit je {size} füllen sich in Reihenfolge der Anmeldung.",
  "f4a.panel.closedSay": "Die Anmeldung ist geschlossen. Die Kapitäne wählen die Teams nach dem Check-in.",
  "f4a.panel.draftSay": "Die Kapitäne wählen gerade die Teams.",
  "f4a.withdraw.act": "Abmelden",
  "f4a.withdraw.ask": "Von der Liste abmelden? Du verlierst Nummer {n}.",
  "f4a.withdraw.yes": "Abmelden",
  "f4a.withdraw.stay": "Auf der Liste bleiben",

  // the DRAFT tab before the draft
  "f4a.draft.how": "So funktioniert der Draft",
  "f4a.draft.step1": "Das Check-in endet. Die eingecheckten Spieler zählen in Reihenfolge der Anmeldung, in ganzen Teams mit je {size}.",
  "f4a.draft.step2": "Die Spieler mit der höchsten Wertung sind die Kapitäne, einer für jedes Team.",
  "f4a.draft.step3": "Der Kapitän mit der niedrigsten Wertung wählt zuerst. Jede Runde läuft in die andere Richtung.",
  "f4a.draft.step4": "Wenn alle Teams voll sind, starten die Matches wie bei einem Ladle.",
  "f4a.draft.captainsNow": "Kapitäne jetzt",
  "f4a.draft.captainsCount": { one: "1 Kapitän", other: "{n} Kapitäne" },
  "f4a.draft.firstPick": "Erste Wahl",
  "f4a.draft.noCaptains": "Noch keine Kapitäne. Ein Team braucht {size} Spieler.",
  "f4a.draft.captainsHint": "Das ändert sich, bis das Check-in endet. Der Organisator kann auch einen Kapitän ändern.",
  "f4a.draft.captainsHintClosed": "Das Check-in ist geschlossen. Der Organisator startet den Draft und kann noch einen Kapitän ändern.",

  // the bar
  "f4a.bar.round": "Runde {n}",
  "f4a.bar.onClock": "Am Zug",
  "f4a.bar.yourPick": "Deine Wahl",
  "f4a.bar.yourPickSay": "Wähle einen Spieler im Pool und bestätige die Wahl unter der Liste.",
  "f4a.bar.picking": "Kapitän {name} wählt jetzt.",
  "f4a.bar.until": { one: "Du bist als Nächster dran.", other: "Du bist in {n} Wahlen dran." },
  "f4a.bar.paused": "Draft pausiert",
  "f4a.bar.pausedSay": "Der Organisator hat den Draft pausiert. Die Wahlen warten.",
  "f4a.bar.done": "Draft beendet",
  "f4a.bar.doneSay": "Die Teams stehen fest. Der Organisator erstellt als Nächstes den Spielplan.",
  "f4a.bar.doneSchedule": "Die Teams stehen fest. Den Spielplan siehst du in den Phasen-Tabs.",
  "f4a.bar.picksMade": "Wahlen",
  "f4a.bar.next": "Als Nächstes",

  // the board
  "f4a.board.title": "Tafel",
  "f4a.board.count": "{made} von {total} Wahlen",
  "f4a.board.round": "Runde",
  "f4a.board.roundN": "R{n}",
  "f4a.board.waits": "Wartet",
  "f4a.board.byOrganizer": "Organisator",
  "f4a.board.auto": "Automatisch",

  // the pool
  "f4a.pool.title": "Pool",
  "f4a.pool.empty": "Im Pool ist niemand mehr.",
  "f4a.pool.pickName": "{name} wählen",
  "f4a.pool.pickNone": "Wähle einen Spieler",
  "f4a.pool.signed": "#{n}",
  "f4a.pool.reserveSay": "Nicht gewählt. Der Organisator kann einen Ersatzspieler nachrücken lassen, wenn ein Spieler nicht kommt.",

  // EDIT TEAM of a drafted team
  "f4a.edit.rosterSay": "Der Draft hat das Aufgebot gebildet. Bitte den Organisator, einen Spieler zu ändern.",

  // the platform's refusals
  "f4a.err.alreadySignedUp": "Du stehst schon auf der Liste.",
  "f4a.err.notYourTurn": "Du bist jetzt nicht dran.",
  "f4a.err.stale": "Eine andere Wahl kam zuerst. Sieh dir die Tafel an und wähle neu.",
  "f4a.err.notInPool": "Dieser Spieler ist jetzt nicht im Pool. Wähle einen anderen Spieler.",
  "f4a.err.paused": "Der Draft ist pausiert. Warte auf den Organisator.",
  "f4a.err.draftRoster": "Der Draft hat das Aufgebot gebildet. Bitte den Organisator, einen Spieler zu ändern.",
  "f4a.bar.last": "{team} hat {name} gewählt",
  "f4a.board.yourTeam": "Dein Team",
  "f4a.pool.yourTeam": "Dein Team: {names}",
  "f4a.act.signUpNew": "Als neuer Spieler anmelden",
  "f4a.chip.draftLive": "Draft live",
  "f4a.chip.draftPaused": "Draft pausiert",
  "f4a.hero.pick": "Pick {n} von {total}",
  "f4a.me.playFor": "Du spielst für {team}. Der Organisator erstellt als Nächstes den Spielplan.",
  "f4a.me.draftDone": "Der Draft ist fertig. Der Organisator erstellt als Nächstes den Spielplan.",
  "f4a.bar.timeTaken": "Verstrichene Zeit",
  "f4a.panel.checkIn": "Check-in zum Spielen",
  "f4a.panel.checkInSay": "Checke ein, bevor der Check-in schließt. Sonst nimmt der nächste Spieler der Liste deinen Platz.",
  "f4a.sheet.onList": "Schon auf der Discord-Liste? Suche deinen Namen unter SPIELER und drücke DAS BIN ICH. Melde dich nicht erneut an.",
  "f4a.bar.timeLeft": "Restzeit",
  "f4a.bar.autoPick": "Dann wählt die Plattform den bestbewerteten Spieler im Pool.",
  "f4a.ask.mine": "Du hast gefragt: Der Organisator prüft es",
  "f4a.ask.pending": "Angefragt",
  "f4a.ask.confirm": "{name} anfragen? Der Organisator prüft es.",
  "f4a.ask.send": "Anfragen",
  "f4a.ask.cancel": "Abbrechen",
  "f4a.ask.hint": "Unter einem anderen Namen auf der Discord-Liste? Drücke DAS BIN ICH bei deinem Namen. Der Organisator prüft es.",
  "f4a.ask.panelTitle": "Wartet auf den Organisator",
  "f4a.ask.panelSay": "Du hast den Platz von {name} angefragt. Der Organisator prüft es.",
  "f4a.ask.takeBack": "Zurücknehmen",
  "f4a.ask.heroSay": "Du hast Nummer {n} ({name}) angefragt. Der Organisator prüft es.",
  "f4a.err.claimPending": "Ein anderer Spieler hat diesen Platz zuerst angefragt. Der Organisator entscheidet.",
  "f4a.err.claimRequestOpen": "Du hast schon einen anderen Platz angefragt. Nimm diese Anfrage zuerst zurück.",
  "f4a.err.noClaimRequest": "Es gibt keine Anfrage zum Zurücknehmen.",
  "f4a.match.gameScore": "Spiel {n}: {score}",
  "f4a.match.games": "{n} Spiele bis {limit}"
} satisfies Translation<typeof En>;
