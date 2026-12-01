/** -*- mode: typescript-ts-mode; tab-width: 4; indent-tabs-mode: nil -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation; either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program; if not, write to the Free Software Foundation, Inc., 51
 * Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */

import { enFlat } from './en.js';
import { catalogueSchema, flatten, type Catalogue } from './translate.js';

/** French, checked against the English keys when the module loads. */
const fr: Catalogue = {
    app: {
        name: 'compass',
    },
    shell: {
        mainNav: 'Principal',
        environment: 'Environnement',
        later: 'plus tard',
        language: 'Langue',
        theme: {
            toLight: 'Passer au thème clair',
            toDark: 'Passer au thème sombre',
        },
    },
    environments: {
        loading: 'Lecture des environnements depuis compass.http…',
        lastSync: {
            one: 'synchronisé {when} · {count} document',
            other: 'synchronisé {when} · {count} documents',
        },
        none: "compass.http n'a aucun environnement que cette vue peut lire.",
        noneFix: 'Lancez compass sync dans un checkout, puis rechargez cette page.',
        unknown: "compass.http n'a aucun environnement nommé {environment}.",
        openDefault: 'Ouvrir {environment}',
        failed: "compass.http n'a pas répondu avec les environnements : {reason}",
        unreadable:
            'compass.http a répondu avec les environnements sous une forme que ce compass.web ne sait pas lire. Recompilez compass.web avec le compass qui le sert.',
    },
    screen: {
        environment: 'Environnement {environment}',
        notBuilt: 'Pas encore construit',
        builtBy: '{task} construit {what}.',
        unknown: "compass.web n'a aucun écran nommé {screen}.",
    },
    search: {
        label: 'Rechercher dans les documents',
        hint: 'Tapez des mots, "une phrase", or, ou -un mot à exclure.',
        count: {
            one: '{count} section correspond',
            other: '{count} sections correspondent',
        },
        showing: 'de {from} à {to}, les plus proches en premier',
        searching: 'Recherche…',
        none: 'Aucune section ne correspond à {query}.',
        noneFix: 'Essayez moins de mots, ou retirez un filtre.',
        failed: "compass.http n'a pas répondu à la recherche : {reason}",
        unreadable:
            'compass.http a répondu à la recherche sous une forme que ce compass.web ne sait pas lire. Recompilez compass.web avec le compass qui le sert.',
        crumbs: 'Où se trouve le lien',
        top: 'Haut de la page',
        noId: "Ce document n'a pas de :ID:, donc compass.web ne peut pas l'ouvrir.",
        otherSections: 'Autres sections qui correspondent',
        filters: 'Filtres',
        any: 'Tous',
        clear: 'Retirer les filtres',
        removeTag: "Retirer l'étiquette {tag}",
        facet: {
            type: 'Type',
            state: 'État',
            sprint: 'Sprint',
            tag: 'Étiquette',
            level: 'Niveau',
            audience: 'Public',
        },
        option: '{value} ({count})',
        kind: {
            knowledge: 'Connaissance',
            work_history: 'Historique du travail',
        },
        kindTitle: {
            knowledge: 'Une page de la base de connaissances',
            work_history: "L'historique du travail : une page sous doc/agile/",
        },
        pages: 'Pages de résultats',
        previous: 'Précédent',
        next: 'Suivant',
        page: 'Page {page} sur {pages}',
    },
    documents: {
        loading: 'Liste des documents…',
        failed: "compass.http n'a pas répondu avec les documents : {reason}",
        count: { one: '{count} document, par chemin', other: '{count} documents, par chemin' },
        pages: 'Pages de documents',
    },
    document: {
        loading: 'Lecture du document…',
        failed: "compass.http n'a pas répondu avec le document : {reason}",
        updated: 'Mis à jour le {date}',
        outline: 'Sur cette page',
        backlinks: 'Rétroliens',
        forwardLinks: 'Liens sortants',
        noBacklinks: 'Rien ne renvoie ici.',
        noForwardLinks: 'Ce document ne renvoie à aucun autre.',
        backlinksFailed: "compass.http n'a pas répondu avec ce qui renvoie ici : {reason}",
        top: 'Début',
        notInView: 'Hors de cette vue',
        linkCount: { one: '{count} lien', other: '{count} liens' },
        linksFrom: 'Liens depuis {title}',
        expandAll: 'Tout déplier',
        collapseAll: 'Tout replier',
        excerptLink: 'Ouvrez le document source pour suivre ce lien',
        headingLink: 'Lien vers ce titre',
        unresolved: "{link} n'est pas un document que cette vue contient.",
        noImage: "Pas d'image à {path}",
        imageLink: "Télécharge l'image {path}",
        imageFailed: "compass.http n'a pas répondu avec l'image {path} : {reason}",
    },
    sprint: {
        loading: 'Lecture du sprint…',
        failed: "compass.http n'a pas répondu avec le sprint : {reason}",
        noneStarted: 'Aucun sprint n’est STARTED dans {environment}. Choisissez-en un ci-dessus.',
        picker: 'Sprint',
        day: 'Jour {day}',
        started: 'commencé le {date}',
        ends: 'se termine le {date}',
        noEnd: 'sans date de fin',
        openPage: 'Ouvrir la page du sprint',
        views: 'Vues du sprint',
        board: 'Tableau',
        charts: 'Graphiques',
        backlog: 'Backlog',
        stories: 'Histoires',
        inFlight: 'En cours',
        blocked: 'Bloquées',
        tasksDone: 'Tâches terminées',
        filter: 'Chercher des histoires et des tâches',
        filterLabel: 'Chercher dans le tableau',
        shown: '{shown} histoires sur {total}',
        clear: 'Effacer',
        empty: 'Rien ici',
        tasks: {
            one: '{count} tâche, {done} terminée',
            other: '{count} tâches, {done} terminées',
        },
        progress: '{done} tâches terminées sur {count}',
        scenarios: { one: '{count} scénario', other: '{count} scénarios' },
        toTest: '{count} à tester',
        tested: 'testé',
        openNotes: { one: '{count} note ouverte', other: '{count} notes ouvertes' },
    },
    charts: {
        loading: 'Calcul des graphiques…',
        failed: "compass.http n'a pas répondu pour les graphiques : {reason}",
        velocity: 'Vélocité',
        velocityNote: "Histoires terminées dans chaque sprint de l'environnement.",
        velocityTip: {
            one: '{sprint} : {count} histoire terminée',
            other: '{sprint} : {count} histoires terminées',
        },
        burnup: 'Burn-up',
        burnupNote:
            'Tâches terminées, cumulées par le jour où chacune a fini dans le tableau de son histoire, face à toutes les tâches du sprint.',
        burnupTruncated:
            'Tâches terminées, cumulées par le jour où chacune a fini dans le tableau de son histoire, face à toutes les tâches du sprint. Le sprint dure plus de {days} jours ; la courbe commence le {from}, au total terminé avant cette date.',
        burnupTip: '{date} : {done} tâches terminées sur {scope}',
        perDay: 'Tâches terminées par jour',
        perDayNote:
            "Tâches finies chaque jour du sprint. Les jours après aujourd'hui sont dessinés en contour.",
        noStart: "Ce sprint n'a pas de date de début.",
        perDayTruncated:
            'Le sprint dure plus de {days} jours ; seuls {days} sont dessinés, du {from} au {to}.',
        dayTip: 'Jour {day}, {date} : {done} terminées',
        dayTipFuture: "Jour {day}, {date} : {done} terminées (après aujourd'hui)",
        byState: 'Tâches par état',
        byStateNote: 'Toutes les tâches du sprint, selon l’état que donne leur page.',
        stateTip: { one: '{state} : {count} tâche', other: '{state} : {count} tâches' },
        noneDone: "Aucune tâche n'a encore de date de fin.",
        scopeOf: 'Périmètre {scope}',
        doneAtEnd: '{done} terminées',
        done: 'Terminées',
        scope: 'Périmètre',
        table: 'Tableau',
        chart: 'Graphique',
        sprint: 'Sprint',
        storiesDone: 'Histoires terminées',
        date: 'Date',
        day: 'Jour',
        tasksDone: 'Tâches terminées',
        state: 'État',
        tasks: 'Tâches',
        future: '{done} (à venir)',
        disagree: {
            one: 'Les tableaux des histoires et les pages des tâches divergent sur {count} tâche.',
            other: 'Les tableaux des histoires et les pages des tâches divergent sur {count} tâches.',
        },
        leftOut: "Un graphique qui lit l'une des deux sources laisse la tâche de côté.",
        kind: {
            row_without_document: 'Une ligne sans page de tâche ({count}) :',
            document_without_row: 'Une page de tâche sans ligne ({count}) :',
            done_without_end_date:
                "Terminée sans date de fin dans le tableau * Tasks de l'histoire ({count}) :",
            done_before_start:
                'Terminée avant le début du sprint, le burn-up la laisse de côté ({count}) :',
            row_state_differs: "L'état de la ligne n'est pas celui de la page ({count}) :",
        },
        inStory: 'dans {story}',
        states: 'ligne {row}, page {page}',
        computed:
            "Calculés à la demande à partir de ce que la synchronisation a stocké à {synced} ; aujourd'hui est le {today}.",
    },
    backlog: {
        loading: 'Lecture du backlog…',
        failed: "compass.http n'a pas répondu avec le backlog : {reason}",
        bucket: {
            inbox: 'Boîte de réception',
            next: 'Ensuite',
            deferred: 'Reporté',
            discarded: 'Écarté',
        },
        item: 'Élément',
        kind: 'Genre',
        description: 'Description',
        updated: 'Mis à jour',
        capture: 'Capture',
        story: { one: 'Histoire, {count} tâche', other: 'Histoire, {count} tâches' },
        emptyBucket: 'Rien dans ce panier.',
    },
    workItem: {
        failed: "compass.http n'a pas répondu avec l'élément de travail : {reason}",
        testingFailed: "compass.http n'a pas répondu avec les scénarios de test : {reason}",
        trail: 'Où il se trouve',
        noSprint: 'Dans aucun sprint',
        tasks: 'Tâches',
        done: '{done} sur {count} terminées',
        task: 'Tâche',
        state: 'État',
        start: 'Début',
        end: 'Fin',
        story: 'Histoire',
        branch: 'Branche',
        pr: 'Pull request',
        blockedOn: 'Bloqué par',
        none: 'Aucun',
        scenarios: 'Scénarios de test',
        noStoryScenarios: "Cette histoire n'a pas de scénario de test.",
        noTaskScenarios: 'Aucun scénario de test ne vérifie cette tâche.',
        scenario: 'Scénario',
        verifies: 'Vérifie',
        lastRun: 'Dernière exécution',
        notes: 'Notes',
        neverRun: 'Jamais exécuté',
        run: 'Exécution {id}, {outcome}',
        runBy: 'par {tester}, {when}',
        changedSince: 'étapes modifiées depuis',
    },
    screens: {
        search: {
            title: 'Recherche',
            task: 'Search the documents in the browser',
            what: 'la recherche pendant la frappe, avec extraits, facettes et filtres, chaque résultat ouvrant son document à la section trouvée',
        },
        documents: {
            title: 'Documents',
            task: 'Read a document in the browser',
            what: 'la vue du document : ses métadonnées, son org rendu dans le navigateur, ses liens, ancres, images et rétroliens',
        },
        sprint: {
            title: 'Sprint',
            task: 'Show the sprint board, its stories and its tasks',
            what: "le tableau kanban d'un sprint, le backlog, et les vues d'histoire et de tâche",
        },
        testing: {
            title: 'Tests',
            task: 'Run test scenarios with screenshots in the browser',
            what: 'ce qui doit être testé et le lanceur de scénarios pas à pas avec captures d’écran',
        },
        graph: {
            title: 'Graphe',
            task: 'Draw the link graph in WebGL',
            what: "le graphe des liens par ID de l'environnement en WebGL, avec recherche, un graphe local et les calques Zettelkasten",
        },
        agent: {
            title: 'Agent',
            task: 'Talk to the compass agent in the browser',
            what: 'un agent compass sur llama.cpp qui répond à partir des documents et les cite',
        },
    },
};

export const frFlat = catalogueSchema(enFlat).parse(flatten(fr));
