// Português (Brasil): the Fort4all texts. Draft translation; corrections welcome.
import type { Translation } from "../..";
import type { fort4all as En } from "../../en/fort4all";

export const fort4all = {
  // the event page's cells
  "f4a.cell.players": "Jogadores",
  "f4a.cell.draft": "Draft",

  // the acts
  "f4a.act.signUp": "Inscrever-se",
  "f4a.act.viewPlayers": "Ver jogadores",
  "f4a.act.watchDraft": "Ver o draft",
  "f4a.act.makePick": "Faça sua escolha",

  // the hero's line: where I stand
  "f4a.me.in": "Você é o número {n}. Você joga se a lista não mudar.",
  "f4a.me.reserve": "Você é o número {n}, na reserva. Mais inscrições podem formar mais uma equipe.",
  "f4a.me.closed": "A inscrição está encerrada.",
  "f4a.me.checkInSay": "Você é o número {n}. Faça o check-in para manter seu lugar.",
  "f4a.me.checkedInAt": "Você fez o check-in. Você é o número {n}.",
  "f4a.me.checkedIn": "Você fez o check-in.",
  "f4a.me.lateSignUp": "A inscrição ainda está aberta. Um jogador que se inscreve agora faz o check-in na hora.",
  "f4a.me.missed": "Você não fez o check-in, então não joga neste evento.",
  "f4a.me.ready": "Você joga. Os capitães escolhem as equipes em breve.",
  "f4a.me.readyCaptain": "Você joga e é capitão. O draft começa em breve.",
  "f4a.me.readyReserve": "Você está na reserva. O organizador pode chamar você se um jogador não vier.",
  "f4a.me.draftSoon": "O check-in está encerrado. Os capitães escolhem as equipes em breve.",
  "f4a.me.pickNow": "É a sua vez de escolher. Escolha um jogador do pool.",
  "f4a.me.captain": "Você é capitão.",
  "f4a.me.captainUntil": { one: "Você é capitão. Sua escolha é a próxima depois desta.", other: "Você é capitão. Sua escolha vem em {n} escolhas." },
  "f4a.me.picked": "{team} escolheu você.",
  "f4a.me.inPool": "Você está no pool. Um capitão pode escolher você.",
  "f4a.me.reserveDraft": "Você está na reserva. O organizador pode chamar você se um jogador não vier.",

  // a rating: the tronstats.gg Fortress ladder rank
  "f4a.rating.none": "Sem pontuação",
  "f4a.rating.rp": "RP",
  "f4a.rating.provisional": "Classificação inicial",
  "f4a.rating.byOrganizer": "Pontuação definida pelo organizador",

  // the team blocks

  // the PLAYERS tab
  "f4a.list.count": { one: "1 inscrito", other: "{n} inscritos" },
  "f4a.list.empty": "Ninguém se inscreveu ainda.",
  "f4a.list.label": "A lista de inscritos",
  "f4a.list.basisAll": "As vagas seguem a ordem de inscrição. Só jogam equipes completas de {size}. Depois que o check-in encerra, só contam os jogadores que fizeram o check-in.",
  "f4a.list.basisIn": "O check-in está encerrado. Só contam os jogadores que fizeram o check-in, na ordem de inscrição.",
  "f4a.list.locked": "O draft começou. A lista não muda mais.",
  "f4a.group.in": "Vagas {from} a {to}",
  "f4a.group.reserve": "Reserva",
  "f4a.group.missing": { one: "Mais 1 forma uma equipe", other: "Mais {n} formam uma equipe" },
  "f4a.group.out": "Sem check-in",
  "f4a.group.outSay": "Estes jogadores não fizeram o check-in. Eles não jogam.",
  "f4a.cut.line": "{n} jogam",
  "f4a.cut.none": "Ninguém joga ainda",
  "f4a.cut.reserve": "Os jogadores abaixo da linha são a reserva.",
  "f4a.open": "Vaga livre",
  "f4a.you": "Você",
  "f4a.captain": "Capitão",
  "f4a.captain.projectedHint": "Capitão se o draft começasse agora: as maiores pontuações entre os jogadores que jogam.",
  "f4a.checkedIn": "Check-in feito",
  "f4a.notCheckedIn": "Sem check-in",

  // the hub and the overview
  "f4a.hub.signedUp": { one: "1 inscrito", other: "{n} inscritos" },
  "f4a.format.draft": "Draft de capitães: os jogadores com maior pontuação são os capitães. Eles escolhem suas equipes em ordem de serpente.",
  "f4a.ov.teamSize": "{size} jogadores, sem reservas. Uma partida precisa de {min} de cada lado.",
  "f4a.ov.how": "Inscreva-se sozinho. As equipes de {size} se enchem na ordem de inscrição.",

  // THAT'S ME
  "f4a.claim.label": "Seu nome na lista",
  "f4a.claim.title": "O organizador colocou {name} na lista como número {n}.",
  "f4a.claim.say": "Se for você, assuma a vaga. Você mantém o número dela na lista.",
  "f4a.claim.act": "Sou eu",

  // the sign-up sheet
  "f4a.sheet.title": "Inscrever-se",
  "f4a.sheet.place": "Você recebe o número {n} na lista.",
  "f4a.sheet.placeLate": "Você recebe o número {n} na lista e faz o check-in na hora.",
  "f4a.sheet.say": "Inscreva-se sozinho. As equipes de {size} se enchem na ordem de inscrição. Os jogadores com maior pontuação são os capitães e escolhem as equipes depois do check-in.",
  "f4a.sheet.name": "Nome",
  "f4a.sheet.nameHint": "O nome com que você joga.",

  // YOUR PLACE
  "f4a.panel.in": "Você joga",
  "f4a.panel.inSay": "Seu número está em uma equipe completa. Uma inscrição posterior não move você.",
  "f4a.panel.inLocked": "O draft começou. Você está nele.",
  "f4a.panel.reserve": "Reserva",
  "f4a.panel.reserveMore": { one: "Mais 1 inscrição forma mais uma equipe.", other: "Mais {n} inscrições formam mais uma equipe." },
  "f4a.panel.reserveSay": "O organizador pode chamar você se um jogador não vier.",
  "f4a.panel.rating": "Pontuação",
  "f4a.panel.captainNow": "Sim, se o draft começasse agora",
  "f4a.panel.captainYes": "Sim",
  "f4a.panel.noRating": "Ainda sem pontuação. O organizador liga os jogadores ao tronstats.gg antes do draft.",
  "f4a.panel.picked": "O capitão {captain} escolheu você",
  "f4a.panel.open": "O número {n} é o próximo",
  "f4a.panel.openSay": "Inscreva-se sozinho. As equipes de {size} se enchem na ordem de inscrição. Os capitães escolhem as equipes depois do check-in.",
  "f4a.panel.openLateSay": "A inscrição ainda está aberta. Um jogador que se inscreve agora faz o check-in na hora. As equipes de {size} se enchem na ordem de inscrição.",
  "f4a.panel.closedSay": "A inscrição está encerrada. Os capitães escolhem as equipes depois do check-in.",
  "f4a.panel.draftSay": "Os capitães estão escolhendo as equipes.",
  "f4a.withdraw.act": "Desistir",
  "f4a.withdraw.ask": "Sair da lista? Você perde o número {n}.",
  "f4a.withdraw.yes": "Sair",
  "f4a.withdraw.stay": "Ficar na lista",

  // the DRAFT tab before the draft
  "f4a.draft.how": "Como o draft funciona",
  "f4a.draft.step1": "O check-in encerra. Os jogadores com check-in contam na ordem de inscrição, em equipes completas de {size}.",
  "f4a.draft.step2": "Os jogadores com maior pontuação são os capitães, um para cada equipe.",
  "f4a.draft.step3": "O capitão com menor pontuação escolhe primeiro. Cada rodada vai no sentido contrário.",
  "f4a.draft.step4": "Quando todas as equipes estão completas, as partidas começam como em um Ladle.",
  "f4a.draft.captainsNow": "Capitães agora",
  "f4a.draft.captainsCount": { one: "1 capitão", other: "{n} capitães" },
  "f4a.draft.firstPick": "Primeira escolha",
  "f4a.draft.noCaptains": "Ainda sem capitães. Uma equipe precisa de {size} jogadores.",
  "f4a.draft.captainsHint": "Isto muda até o check-in encerrar. O organizador também pode trocar um capitão.",
  "f4a.draft.captainsHintClosed": "O check-in está encerrado. O organizador inicia o draft e ainda pode trocar um capitão.",

  // the bar
  "f4a.bar.round": "Rodada {n}",
  "f4a.bar.onClock": "Na vez",
  "f4a.bar.yourPick": "Sua escolha",
  "f4a.bar.yourPickSay": "Escolha um jogador no pool e confirme a escolha abaixo da lista.",
  "f4a.bar.picking": "O capitão {name} escolhe agora.",
  "f4a.bar.until": { one: "Sua escolha é a próxima.", other: "Sua escolha vem em {n} escolhas." },
  "f4a.bar.paused": "Draft pausado",
  "f4a.bar.pausedSay": "O organizador pausou o draft. As escolhas esperam.",
  "f4a.bar.done": "Draft concluído",
  "f4a.bar.doneSay": "As equipes estão prontas. O organizador faz o calendário em seguida.",
  "f4a.bar.doneSchedule": "As equipes estão prontas. Veja o calendário nas abas das fases.",
  "f4a.bar.picksMade": "Escolhas",
  "f4a.bar.next": "Próxima",

  // the board
  "f4a.board.title": "Quadro",
  "f4a.board.count": "{made} de {total} escolhas",
  "f4a.board.round": "Rodada",
  "f4a.board.roundN": "R{n}",
  "f4a.board.waits": "Espera",
  "f4a.board.byOrganizer": "Organizador",
  "f4a.board.auto": "Escolha automática",

  // the pool
  "f4a.pool.title": "Pool",
  "f4a.pool.empty": "Não sobrou ninguém no pool.",
  "f4a.pool.pickName": "Escolher {name}",
  "f4a.pool.pickNone": "Escolha um jogador",
  "f4a.pool.signed": "#{n}",
  "f4a.pool.reserveSay": "Não escolhido. O organizador pode chamar um jogador da reserva se um jogador não vier.",

  // EDIT TEAM of a drafted team
  "f4a.edit.rosterSay": "O draft formou o elenco. Peça ao organizador para trocar um jogador.",

  // the platform's refusals
  "f4a.err.alreadySignedUp": "Você já está na lista.",
  "f4a.err.notYourTurn": "Agora não é a sua vez de escolher.",
  "f4a.err.stale": "Outra escolha veio primeiro. Veja o quadro e escolha de novo.",
  "f4a.err.notInPool": "Esse jogador não está mais no pool. Escolha outro jogador.",
  "f4a.err.paused": "O draft está pausado. Espere o organizador.",
  "f4a.err.draftRoster": "O draft formou o elenco. Peça ao organizador para trocar um jogador.",
  "f4a.bar.last": "{team} escolheu {name}",
  "f4a.board.yourTeam": "Sua equipe",
  "f4a.pool.yourTeam": "Sua equipe: {names}",
  "f4a.act.signUpNew": "Inscrever-se como novo jogador",
  "f4a.chip.draftLive": "Draft ao vivo",
  "f4a.chip.draftPaused": "Draft pausado",
  "f4a.hero.pick": "Escolha {n} de {total}",
  "f4a.me.playFor": "Você joga pela {team}. O organizador faz a programação em seguida.",
  "f4a.me.draftDone": "O draft terminou. O organizador faz a programação em seguida.",
  "f4a.bar.timeTaken": "Tempo gasto",
  "f4a.panel.checkIn": "Faça check-in para jogar",
  "f4a.panel.checkInSay": "Faça check-in antes que ele feche. Se não, o próximo jogador da lista fica com sua vaga.",
  "f4a.sheet.onList": "Já está na lista do Discord? Procure seu nome em JOGADORES e toque em SOU EU. Não se inscreva de novo.",
  "f4a.bar.timeLeft": "Tempo restante",
  "f4a.bar.autoPick": "Depois, a plataforma escolhe o jogador com melhor classificação no pool.",
  "f4a.ask.mine": "Você pediu: o organizador confere",
  "f4a.ask.pending": "Pedido",
  "f4a.ask.confirm": "Pedir {name}? O organizador confere.",
  "f4a.ask.send": "Pedir",
  "f4a.ask.cancel": "Cancelar",
  "f4a.ask.hint": "Na lista do Discord com outro nome? Toque em SOU EU no seu nome. O organizador confere.",
  "f4a.ask.panelTitle": "Esperando o organizador",
  "f4a.ask.panelSay": "Você pediu a vaga de {name}. O organizador confere.",
  "f4a.ask.takeBack": "Retirar",
  "f4a.ask.heroSay": "Você pediu o número {n} ({name}). O organizador confere.",
  "f4a.err.claimPending": "Outro jogador pediu esta vaga antes. O organizador decide.",
  "f4a.err.claimRequestOpen": "Você já pediu outra vaga. Retire esse pedido primeiro.",
  "f4a.err.noClaimRequest": "Não há pedido para retirar.",
  "f4a.match.gameScore": "Jogo {n}: {score}",
  "f4a.match.games": "{n} jogos até {limit}"
} satisfies Translation<typeof En>;
