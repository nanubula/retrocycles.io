// Français: the Fort4all texts. Draft translation; corrections welcome.
import type { Translation } from "../..";
import type { fort4all as En } from "../../en/fort4all";

export const fort4all = {
  // the event page's cells
  "f4a.cell.players": "Joueurs",
  "f4a.cell.draft": "Draft",

  // the acts
  "f4a.act.signUp": "S'inscrire",
  "f4a.act.viewPlayers": "Voir les joueurs",
  "f4a.act.watchDraft": "Suivre le draft",
  "f4a.act.makePick": "Fais ton choix",

  // the hero's line: where I stand
  "f4a.me.in": "Tu es le numéro {n}. Tu joues si la liste ne change pas.",
  "f4a.me.reserve": "Tu es le numéro {n}, dans la réserve. D'autres inscriptions peuvent former une équipe de plus.",
  "f4a.me.closed": "Les inscriptions sont fermées.",
  "f4a.me.checkInSay": "Tu es le numéro {n}. Fais ton check-in pour garder ta place.",
  "f4a.me.checkedInAt": "Tu as fait ton check-in. Tu es le numéro {n}.",
  "f4a.me.checkedIn": "Tu as fait ton check-in.",
  "f4a.me.lateSignUp": "Les inscriptions sont encore ouvertes. Un joueur qui s'inscrit maintenant a son check-in tout de suite.",
  "f4a.me.missed": "Tu n'as pas fait ton check-in, donc tu ne joues pas dans cet événement.",
  "f4a.me.ready": "Tu joues. Les capitaines choisissent bientôt les équipes.",
  "f4a.me.readyCaptain": "Tu joues, et tu es capitaine. Le draft commence bientôt.",
  "f4a.me.readyReserve": "Tu es dans la réserve. L'organisateur peut t'appeler si un joueur ne vient pas.",
  "f4a.me.draftSoon": "Le check-in est fermé. Les capitaines choisissent bientôt les équipes.",
  "f4a.me.pickNow": "C'est ton choix. Choisis un joueur dans le pool.",
  "f4a.me.captain": "Tu es capitaine.",
  "f4a.me.captainUntil": { one: "Tu es capitaine. Ton choix est juste après celui-ci.", other: "Tu es capitaine. Ton choix vient dans {n} choix." },
  "f4a.me.picked": "{team} t'a choisi.",
  "f4a.me.inPool": "Tu es dans le pool. Un capitaine peut te choisir.",
  "f4a.me.reserveDraft": "Tu es dans la réserve. L'organisateur peut t'appeler si un joueur ne vient pas.",

  // a rating: the tronstats.gg Fortress ladder rank
  "f4a.rating.none": "Pas de classement",
  "f4a.rating.rp": "RP",
  "f4a.rating.provisional": "Placement",
  "f4a.rating.byOrganizer": "Classement fixé par l'organisateur",

  // the team blocks

  // the PLAYERS tab
  "f4a.list.count": { one: "{n} inscrit", other: "{n} inscrits" },
  "f4a.list.empty": "Personne ne s'est encore inscrit.",
  "f4a.list.label": "La liste des inscrits",
  "f4a.list.basisAll": "Les places suivent l'ordre d'inscription. Seules les équipes complètes de {size} jouent. Après la fin du check-in, seuls les joueurs qui ont fait leur check-in comptent.",
  "f4a.list.basisIn": "Le check-in est fermé. Seuls les joueurs qui ont fait leur check-in comptent, dans l'ordre d'inscription.",
  "f4a.list.locked": "Le draft a commencé. La liste ne change plus.",
  "f4a.group.in": "Places {from} à {to}",
  "f4a.group.reserve": "Réserve",
  "f4a.group.missing": { one: "{n} de plus forme une équipe", other: "{n} de plus forment une équipe" },
  "f4a.group.out": "Check-in non fait",
  "f4a.group.outSay": "Ces joueurs n'ont pas fait leur check-in. Ils ne jouent pas.",
  "f4a.cut.line": "{n} jouent",
  "f4a.cut.none": "Personne ne joue encore",
  "f4a.cut.reserve": "Les joueurs sous la ligne sont la réserve.",
  "f4a.open": "Place libre",
  "f4a.you": "Toi",
  "f4a.captain": "Capitaine",
  "f4a.captain.projectedHint": "Capitaine si le draft commençait maintenant : les meilleurs classements parmi les joueurs qui jouent.",
  "f4a.checkedIn": "Check-in fait",
  "f4a.notCheckedIn": "Check-in non fait",

  // the hub and the overview
  "f4a.hub.signedUp": { one: "{n} inscrit", other: "{n} inscrits" },
  "f4a.format.draft": "Draft par capitaines : les joueurs les mieux classés sont les capitaines. Ils choisissent leurs équipes en serpentin.",
  "f4a.ov.teamSize": "{size} joueurs, sans remplaçants. Un match demande {min} de chaque côté.",
  "f4a.ov.how": "Inscris-toi seul. Les équipes de {size} se remplissent dans l'ordre d'inscription.",

  // THAT'S ME
  "f4a.claim.label": "Ton nom sur la liste",
  "f4a.claim.title": "L'organisateur a mis {name} sur la liste au numéro {n}.",
  "f4a.claim.say": "Si c'est toi, prends la place. Tu gardes son numéro dans la liste.",
  "f4a.claim.act": "C'est moi",

  // the sign-up sheet
  "f4a.sheet.title": "S'inscrire",
  "f4a.sheet.place": "Tu reçois le numéro {n} dans la liste.",
  "f4a.sheet.placeLate": "Tu reçois le numéro {n} dans la liste, et ton check-in est fait tout de suite.",
  "f4a.sheet.say": "Inscris-toi seul. Les équipes de {size} se remplissent dans l'ordre d'inscription. Les joueurs les mieux classés sont les capitaines, et ils choisissent les équipes après le check-in.",
  "f4a.sheet.name": "Nom",
  "f4a.sheet.nameHint": "Le nom sous lequel tu joues.",

  // YOUR PLACE
  "f4a.panel.in": "Tu joues",
  "f4a.panel.inSay": "Ton numéro est dans une équipe complète. Une inscription plus tardive ne te déplace pas.",
  "f4a.panel.inLocked": "Le draft a commencé. Tu en fais partie.",
  "f4a.panel.reserve": "Réserve",
  "f4a.panel.reserveMore": { one: "1 inscription de plus forme une équipe de plus.", other: "{n} inscriptions de plus forment une équipe de plus." },
  "f4a.panel.reserveSay": "L'organisateur peut t'appeler si un joueur ne vient pas.",
  "f4a.panel.rating": "Classement",
  "f4a.panel.captainNow": "Oui, si le draft commençait maintenant",
  "f4a.panel.captainYes": "Oui",
  "f4a.panel.noRating": "Pas encore de classement. L'organisateur relie les joueurs à tronstats.gg avant le draft.",
  "f4a.panel.picked": "Le capitaine {captain} t'a choisi",
  "f4a.panel.open": "Le numéro {n} est le suivant",
  "f4a.panel.openSay": "Inscris-toi seul. Les équipes de {size} se remplissent dans l'ordre d'inscription. Les capitaines choisissent les équipes après le check-in.",
  "f4a.panel.openLateSay": "Les inscriptions sont encore ouvertes. Un joueur qui s'inscrit maintenant a son check-in tout de suite. Les équipes de {size} se remplissent dans l'ordre d'inscription.",
  "f4a.panel.closedSay": "Les inscriptions sont fermées. Les capitaines choisissent les équipes après le check-in.",
  "f4a.panel.draftSay": "Les capitaines choisissent les équipes.",
  "f4a.withdraw.act": "Se retirer",
  "f4a.withdraw.ask": "Te retirer de la liste ? Tu perds le numéro {n}.",
  "f4a.withdraw.yes": "Me retirer",
  "f4a.withdraw.stay": "Rester sur la liste",

  // the DRAFT tab before the draft
  "f4a.draft.how": "Comment fonctionne le draft",
  "f4a.draft.step1": "Le check-in se ferme. Les joueurs qui ont fait leur check-in comptent dans l'ordre d'inscription, en équipes complètes de {size}.",
  "f4a.draft.step2": "Les joueurs les mieux classés sont les capitaines, un par équipe.",
  "f4a.draft.step3": "Le capitaine le moins bien classé choisit en premier. Chaque tour va dans l'autre sens.",
  "f4a.draft.step4": "Quand toutes les équipes sont complètes, les matchs commencent comme dans un Ladle.",
  "f4a.draft.captainsNow": "Capitaines actuels",
  "f4a.draft.captainsCount": { one: "1 capitaine", other: "{n} capitaines" },
  "f4a.draft.firstPick": "Premier choix",
  "f4a.draft.noCaptains": "Pas encore de capitaines. Une équipe a besoin de {size} joueurs.",
  "f4a.draft.captainsHint": "Cela change jusqu'à la fin du check-in. L'organisateur peut aussi changer un capitaine.",
  "f4a.draft.captainsHintClosed": "Le check-in est fermé. L'organisateur lance le draft et peut encore changer un capitaine.",

  // the bar
  "f4a.bar.round": "Tour {n}",
  "f4a.bar.onClock": "À son tour",
  "f4a.bar.yourPick": "Ton choix",
  "f4a.bar.yourPickSay": "Choisis un joueur dans le pool, puis confirme ton choix sous la liste.",
  "f4a.bar.picking": "Le capitaine {name} choisit maintenant.",
  "f4a.bar.until": { one: "Ton choix est le prochain.", other: "Ton choix vient dans {n} choix." },
  "f4a.bar.paused": "Draft en pause",
  "f4a.bar.pausedSay": "L'organisateur a mis le draft en pause. Les choix attendent.",
  "f4a.bar.done": "Draft terminé",
  "f4a.bar.doneSay": "Les équipes sont prêtes. L'organisateur fait ensuite le calendrier.",
  "f4a.bar.doneSchedule": "Les équipes sont prêtes. Vois le calendrier dans les onglets des phases.",
  "f4a.bar.picksMade": "Choix",
  "f4a.bar.next": "Suivant",

  // the board
  "f4a.board.title": "Tableau",
  "f4a.board.count": "{made} choix sur {total}",
  "f4a.board.round": "Tour",
  "f4a.board.roundN": "T{n}",
  "f4a.board.waits": "Attend",
  "f4a.board.byOrganizer": "Organisateur",
  "f4a.board.auto": "Choix auto",

  // the pool
  "f4a.pool.title": "Pool",
  "f4a.pool.empty": "Il ne reste personne dans le pool.",
  "f4a.pool.pickName": "Choisir {name}",
  "f4a.pool.pickNone": "Choisis un joueur",
  "f4a.pool.signed": "#{n}",
  "f4a.pool.reserveSay": "Non choisi. L'organisateur peut appeler un joueur de la réserve si un joueur ne vient pas.",

  // EDIT TEAM of a drafted team
  "f4a.edit.rosterSay": "Le draft a fait l'effectif. Demande à l'organisateur de changer un joueur.",

  // the platform's refusals
  "f4a.err.alreadySignedUp": "Tu es déjà sur la liste.",
  "f4a.err.notYourTurn": "Ce n'est pas ton tour de choisir.",
  "f4a.err.stale": "Un autre choix est passé avant. Regarde le tableau et choisis de nouveau.",
  "f4a.err.notInPool": "Ce joueur n'est plus dans le pool. Choisis un autre joueur.",
  "f4a.err.paused": "Le draft est en pause. Attends l'organisateur.",
  "f4a.err.draftRoster": "Le draft a fait l'effectif. Demande à l'organisateur de changer un joueur.",
  "f4a.bar.last": "{team} a choisi {name}",
  "f4a.board.yourTeam": "Ton équipe",
  "f4a.pool.yourTeam": "Ton équipe : {names}",
  "f4a.act.signUpNew": "S'inscrire comme nouveau joueur",
  "f4a.chip.draftLive": "Draft en direct",
  "f4a.chip.draftPaused": "Draft en pause",
  "f4a.hero.pick": "Choix {n} sur {total}",
  "f4a.me.playFor": "Tu joues pour {team}. L'organisateur fait le planning ensuite.",
  "f4a.me.draftDone": "Le draft est fini. L'organisateur fait le planning ensuite.",
  "f4a.bar.timeTaken": "Temps écoulé",
  "f4a.panel.checkIn": "Fais ton check-in pour jouer",
  "f4a.panel.checkInSay": "Fais ton check-in avant sa fermeture. Sinon, le joueur suivant de la liste prend ta place.",
  "f4a.sheet.onList": "Déjà sur la liste Discord ? Cherche ton nom dans JOUEURS et appuie sur C'EST MOI. Ne t'inscris pas une deuxième fois.",
  "f4a.bar.timeLeft": "Temps restant",
  "f4a.bar.autoPick": "Ensuite, la plateforme choisit le joueur le mieux classé du pool.",
  "f4a.ask.mine": "Tu as demandé : l'organisateur vérifie",
  "f4a.ask.pending": "Demandé",
  "f4a.ask.confirm": "Demander {name} ? L'organisateur vérifie.",
  "f4a.ask.send": "Demander",
  "f4a.ask.cancel": "Annuler",
  "f4a.ask.hint": "Sur la liste Discord sous un autre nom ? Appuie sur C'EST MOI sur ton nom. L'organisateur vérifie.",
  "f4a.ask.panelTitle": "En attente de l'organisateur",
  "f4a.ask.panelSay": "Tu as demandé la place de {name}. L'organisateur vérifie.",
  "f4a.ask.takeBack": "Retirer",
  "f4a.ask.heroSay": "Tu as demandé le numéro {n} ({name}). L'organisateur vérifie.",
  "f4a.err.claimPending": "Un autre joueur a demandé cette place avant toi. L'organisateur décide.",
  "f4a.err.claimRequestOpen": "Tu as déjà demandé une autre place. Retire d'abord cette demande.",
  "f4a.err.noClaimRequest": "Il n'y a pas de demande à retirer.",
  "f4a.match.gameScore": "Partie {n} : {score}",
  "f4a.match.games": "{n} parties à {limit}"
} satisfies Translation<typeof En>;
