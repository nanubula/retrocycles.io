// Español: the Fort4all texts. Draft translation; corrections welcome.
import type { Translation } from "../..";
import type { fort4all as En } from "../../en/fort4all";

export const fort4all = {
  // the event page's cells
  "f4a.cell.players": "Jugadores",
  "f4a.cell.draft": "Draft",

  // the acts
  "f4a.act.signUp": "Inscribirse",
  "f4a.act.viewPlayers": "Ver jugadores",
  "f4a.act.watchDraft": "Ver el draft",
  "f4a.act.makePick": "Haz tu elección",

  // the hero's line: where I stand
  "f4a.me.in": "Eres el número {n}. Juegas si la lista no cambia.",
  "f4a.me.reserve": "Eres el número {n}, en la reserva. Más inscripciones pueden formar un equipo más.",
  "f4a.me.closed": "La inscripción está cerrada.",
  "f4a.me.checkInSay": "Eres el número {n}. Haz el check-in para conservar tu lugar.",
  "f4a.me.checkedInAt": "Hiciste el check-in. Eres el número {n}.",
  "f4a.me.checkedIn": "Hiciste el check-in.",
  "f4a.me.lateSignUp": "La inscripción sigue abierta. Un jugador que se inscribe ahora hace el check-in al instante.",
  "f4a.me.missed": "No hiciste el check-in, así que no juegas en este evento.",
  "f4a.me.ready": "Juegas. Los capitanes eligen los equipos pronto.",
  "f4a.me.readyCaptain": "Juegas y eres capitán. El draft empieza pronto.",
  "f4a.me.readyReserve": "Estás en la reserva. El organizador puede llamarte si un jugador no viene.",
  "f4a.me.draftSoon": "El check-in está cerrado. Los capitanes eligen los equipos pronto.",
  "f4a.me.pickNow": "Es tu turno de elegir. Elige un jugador del pool.",
  "f4a.me.captain": "Eres capitán.",
  "f4a.me.captainUntil": { one: "Eres capitán. Tu elección es la siguiente después de esta.", other: "Eres capitán. Tu elección llega en {n} elecciones." },
  "f4a.me.picked": "{team} te eligió.",
  "f4a.me.inPool": "Estás en el pool. Un capitán puede elegirte.",
  "f4a.me.reserveDraft": "Estás en la reserva. El organizador puede llamarte si un jugador no viene.",

  // a rating: the tronstats.gg Fortress ladder rank
  "f4a.rating.none": "Sin puntuación",
  "f4a.rating.rp": "RP",
  "f4a.rating.provisional": "Clasificación inicial",
  "f4a.rating.byOrganizer": "Puntuación fijada por el organizador",

  // the team blocks

  // the PLAYERS tab
  "f4a.list.count": { one: "1 inscrito", other: "{n} inscritos" },
  "f4a.list.empty": "Nadie se ha inscrito todavía.",
  "f4a.list.label": "La lista de inscritos",
  "f4a.list.basisAll": "Los lugares van por orden de inscripción. Solo juegan equipos completos de {size}. Cuando se cierra el check-in, solo cuentan los jugadores que hicieron el check-in.",
  "f4a.list.basisIn": "El check-in está cerrado. Solo cuentan los jugadores que hicieron el check-in, por orden de inscripción.",
  "f4a.list.locked": "El draft empezó. La lista ya no cambia.",
  "f4a.group.in": "Plazas {from} a {to}",
  "f4a.group.reserve": "Reserva",
  "f4a.group.missing": { one: "1 más forma un equipo", other: "{n} más forman un equipo" },
  "f4a.group.out": "Sin check-in",
  "f4a.group.outSay": "Estos jugadores no hicieron el check-in. No juegan.",
  "f4a.cut.line": "Juegan {n}",
  "f4a.cut.none": "Aún no juega nadie",
  "f4a.cut.reserve": "Los jugadores bajo la línea son la reserva.",
  "f4a.open": "Plaza libre",
  "f4a.you": "Tú",
  "f4a.captain": "Capitán",
  "f4a.captain.projectedHint": "Capitán si el draft empezara ahora: las mejores puntuaciones entre los jugadores que juegan.",
  "f4a.checkedIn": "Check-in hecho",
  "f4a.notCheckedIn": "Sin check-in",

  // the hub and the overview
  "f4a.hub.signedUp": { one: "1 inscrito", other: "{n} inscritos" },
  "f4a.format.draft": "Draft de capitanes: los jugadores con mejor puntuación son los capitanes. Eligen sus equipos en orden serpiente.",
  "f4a.ov.teamSize": "{size} jugadores, sin suplentes. Una partida necesita {min} en cada lado.",
  "f4a.ov.how": "Inscríbete solo. Los equipos de {size} se llenan por orden de inscripción.",

  // THAT'S ME
  "f4a.claim.label": "Tu nombre en la lista",
  "f4a.claim.title": "El organizador puso a {name} en la lista como número {n}.",
  "f4a.claim.say": "Si eres tú, toma el lugar. Conservas su número en la lista.",
  "f4a.claim.act": "Soy yo",

  // the sign-up sheet
  "f4a.sheet.title": "Inscribirse",
  "f4a.sheet.place": "Recibes el número {n} en la lista.",
  "f4a.sheet.placeLate": "Recibes el número {n} en la lista y haces el check-in al instante.",
  "f4a.sheet.say": "Inscríbete solo. Los equipos de {size} se llenan por orden de inscripción. Los jugadores con mejor puntuación son los capitanes y eligen los equipos después del check-in.",
  "f4a.sheet.name": "Nombre",
  "f4a.sheet.nameHint": "El nombre con el que juegas.",

  // YOUR PLACE
  "f4a.panel.in": "Juegas",
  "f4a.panel.inSay": "Tu número está en un equipo completo. Una inscripción posterior no te mueve.",
  "f4a.panel.inLocked": "El draft empezó. Estás en él.",
  "f4a.panel.reserve": "Reserva",
  "f4a.panel.reserveMore": { one: "1 inscripción más forma un equipo más.", other: "{n} inscripciones más forman un equipo más." },
  "f4a.panel.reserveSay": "El organizador puede llamarte si un jugador no viene.",
  "f4a.panel.rating": "Puntuación",
  "f4a.panel.captainNow": "Sí, si el draft empezara ahora",
  "f4a.panel.captainYes": "Sí",
  "f4a.panel.noRating": "Aún no tienes puntuación. El organizador vincula a los jugadores con tronstats.gg antes del draft.",
  "f4a.panel.picked": "El capitán {captain} te eligió",
  "f4a.panel.open": "El número {n} es el siguiente",
  "f4a.panel.openSay": "Inscríbete solo. Los equipos de {size} se llenan por orden de inscripción. Los capitanes eligen los equipos después del check-in.",
  "f4a.panel.openLateSay": "La inscripción sigue abierta. Un jugador que se inscribe ahora hace el check-in al instante. Los equipos de {size} se llenan por orden de inscripción.",
  "f4a.panel.closedSay": "La inscripción está cerrada. Los capitanes eligen los equipos después del check-in.",
  "f4a.panel.draftSay": "Los capitanes están eligiendo los equipos.",
  "f4a.withdraw.act": "Retirarse",
  "f4a.withdraw.ask": "¿Retirarte de la lista? Pierdes el número {n}.",
  "f4a.withdraw.yes": "Retirarme",
  "f4a.withdraw.stay": "Seguir en la lista",

  // the DRAFT tab before the draft
  "f4a.draft.how": "Cómo funciona el draft",
  "f4a.draft.step1": "El check-in se cierra. Los jugadores con check-in cuentan por orden de inscripción, en equipos completos de {size}.",
  "f4a.draft.step2": "Los jugadores con mejor puntuación son los capitanes, uno por equipo.",
  "f4a.draft.step3": "El capitán con peor puntuación elige primero. Cada ronda va en el sentido contrario.",
  "f4a.draft.step4": "Cuando todos los equipos están completos, las partidas empiezan como en un Ladle.",
  "f4a.draft.captainsNow": "Capitanes ahora",
  "f4a.draft.captainsCount": { one: "1 capitán", other: "{n} capitanes" },
  "f4a.draft.firstPick": "Primera elección",
  "f4a.draft.noCaptains": "Aún no hay capitanes. Un equipo necesita {size} jugadores.",
  "f4a.draft.captainsHint": "Esto cambia hasta que se cierra el check-in. El organizador también puede cambiar un capitán.",
  "f4a.draft.captainsHintClosed": "El check-in está cerrado. El organizador inicia el draft y aún puede cambiar un capitán.",

  // the bar
  "f4a.bar.round": "Ronda {n}",
  "f4a.bar.onClock": "En turno",
  "f4a.bar.yourPick": "Tu elección",
  "f4a.bar.yourPickSay": "Elige un jugador del pool y confirma la elección debajo de la lista.",
  "f4a.bar.picking": "El capitán {name} elige ahora.",
  "f4a.bar.until": { one: "Tu elección es la siguiente.", other: "Tu elección llega en {n} elecciones." },
  "f4a.bar.paused": "Draft en pausa",
  "f4a.bar.pausedSay": "El organizador pausó el draft. Las elecciones esperan.",
  "f4a.bar.done": "Draft terminado",
  "f4a.bar.doneSay": "Los equipos están listos. El organizador hace el calendario a continuación.",
  "f4a.bar.doneSchedule": "Los equipos están listos. Mira el calendario en las pestañas de fase.",
  "f4a.bar.picksMade": "Elecciones",
  "f4a.bar.next": "Siguiente",

  // the board
  "f4a.board.title": "Tablero",
  "f4a.board.count": "{made} de {total} elecciones",
  "f4a.board.round": "Ronda",
  "f4a.board.roundN": "R{n}",
  "f4a.board.waits": "Espera",
  "f4a.board.byOrganizer": "Organizador",
  "f4a.board.auto": "Elección auto",

  // the pool
  "f4a.pool.title": "Pool",
  "f4a.pool.empty": "No queda nadie en el pool.",
  "f4a.pool.pickName": "Elegir a {name}",
  "f4a.pool.pickNone": "Elige un jugador",
  "f4a.pool.signed": "#{n}",
  "f4a.pool.reserveSay": "No elegido. El organizador puede llamar a un jugador de reserva si un jugador no viene.",

  // EDIT TEAM of a drafted team
  "f4a.edit.rosterSay": "El draft formó la plantilla. Pide al organizador que cambie a un jugador.",

  // the platform's refusals
  "f4a.err.alreadySignedUp": "Ya estás en la lista.",
  "f4a.err.notYourTurn": "Ahora no es tu turno de elegir.",
  "f4a.err.stale": "Otra elección llegó antes. Mira el tablero y elige de nuevo.",
  "f4a.err.notInPool": "Ese jugador ya no está en el pool. Elige otro jugador.",
  "f4a.err.paused": "El draft está en pausa. Espera al organizador.",
  "f4a.err.draftRoster": "El draft formó la plantilla. Pide al organizador que cambie a un jugador.",
  "f4a.bar.last": "{team} eligió a {name}",
  "f4a.board.yourTeam": "Tu equipo",
  "f4a.pool.yourTeam": "Tu equipo: {names}",
  "f4a.act.signUpNew": "Inscribirse como jugador nuevo",
  "f4a.chip.draftLive": "Draft en directo",
  "f4a.chip.draftPaused": "Draft en pausa",
  "f4a.hero.pick": "Elección {n} de {total}",
  "f4a.me.playFor": "Juegas para {team}. El organizador hace el calendario a continuación.",
  "f4a.me.draftDone": "El draft ha terminado. El organizador hace el calendario a continuación.",
  "f4a.bar.timeTaken": "Tiempo usado",
  "f4a.panel.checkIn": "Haz check-in para jugar",
  "f4a.panel.checkInSay": "Haz check-in antes de que cierre. Si no, el siguiente jugador de la lista toma tu plaza.",
  "f4a.sheet.onList": "¿Ya estás en la lista de Discord? Busca tu nombre en JUGADORES y pulsa SOY YO. No te inscribas otra vez.",
  "f4a.bar.timeLeft": "Tiempo restante",
  "f4a.bar.autoPick": "Después, la plataforma elige al jugador mejor clasificado del pool.",
  "f4a.ask.mine": "Lo pediste: el organizador lo revisa",
  "f4a.ask.pending": "Pedido",
  "f4a.ask.confirm": "¿Pedir {name}? El organizador lo revisa.",
  "f4a.ask.send": "Pedir",
  "f4a.ask.cancel": "Cancelar",
  "f4a.ask.hint": "¿En la lista de Discord con otro nombre? Pulsa SOY YO en tu nombre. El organizador lo revisa.",
  "f4a.ask.panelTitle": "Esperando al organizador",
  "f4a.ask.panelSay": "Pediste la plaza de {name}. El organizador lo revisa.",
  "f4a.ask.takeBack": "Retirar",
  "f4a.ask.heroSay": "Pediste el número {n} ({name}). El organizador lo revisa.",
  "f4a.err.claimPending": "Otro jugador pidió esta plaza antes. El organizador decide.",
  "f4a.err.claimRequestOpen": "Ya pediste otra plaza. Retira primero esa petición.",
  "f4a.err.noClaimRequest": "No hay ninguna petición que retirar.",
  "f4a.match.gameScore": "Partida {n}: {score}",
  "f4a.match.games": "{n} partidas a {limit}"
} satisfies Translation<typeof En>;
