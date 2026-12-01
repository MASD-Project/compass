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

/** Portuguese, checked against the English keys when the module loads. */
const pt: Catalogue = {
    app: {
        name: 'compass',
    },
    shell: {
        mainNav: 'Principal',
        environment: 'Ambiente',
        later: 'mais tarde',
        language: 'Idioma',
        theme: {
            toLight: 'Mudar para o tema claro',
            toDark: 'Mudar para o tema escuro',
        },
    },
    environments: {
        loading: 'A ler os ambientes do compass.http…',
        lastSync: {
            one: 'sincronizado {when} · {count} documento',
            other: 'sincronizado {when} · {count} documentos',
        },
        none: 'O compass.http não tem nenhum ambiente que esta vista possa ler.',
        noneFix: 'Corra compass sync num checkout e recarregue esta página.',
        unknown: 'O compass.http não tem nenhum ambiente chamado {environment}.',
        openDefault: 'Abrir {environment}',
        failed: 'O compass.http não respondeu com os ambientes: {reason}',
        unreadable:
            'O compass.http respondeu com os ambientes numa forma que este compass.web não consegue ler. Volte a compilar o compass.web com o compass que o serve.',
    },
    screen: {
        environment: 'Ambiente {environment}',
        notBuilt: 'Ainda não construído',
        builtBy: '{task} constrói {what}.',
        unknown: 'O compass.web não tem nenhum ecrã chamado {screen}.',
    },
    search: {
        label: 'Pesquisar os documentos',
        hint: 'Escreva palavras, "uma frase", or, ou -uma palavra a excluir.',
        count: {
            one: '{count} secção corresponde',
            other: '{count} secções correspondem',
        },
        showing: 'a mostrar de {from} a {to}, as mais próximas primeiro',
        searching: 'A pesquisar…',
        none: 'Nenhuma secção corresponde a {query}.',
        noneFix: 'Tente menos palavras, ou limpe um filtro.',
        failed: 'O compass.http não respondeu à pesquisa: {reason}',
        unreadable:
            'O compass.http respondeu à pesquisa numa forma que este compass.web não consegue ler. Volte a compilar o compass.web com o compass que o serve.',
        crumbs: 'Onde a ligação está',
        top: 'Início da página',
        noId: 'Este documento não tem :ID:, por isso o compass.web não o consegue abrir.',
        otherSections: 'Outras secções que correspondem',
        filters: 'Filtros',
        any: 'Qualquer',
        clear: 'Limpar os filtros',
        removeTag: 'Remover a etiqueta {tag}',
        facet: {
            type: 'Tipo',
            state: 'Estado',
            sprint: 'Sprint',
            tag: 'Etiqueta',
            level: 'Nível',
            audience: 'Público',
        },
        option: '{value} ({count})',
        kind: {
            knowledge: 'Conhecimento',
            work_history: 'Histórico do trabalho',
        },
        kindTitle: {
            knowledge: 'Uma página da base de conhecimento',
            work_history: 'O histórico do trabalho: uma página em doc/agile/',
        },
        pages: 'Páginas de resultados',
        previous: 'Anterior',
        next: 'Seguinte',
        page: 'Página {page} de {pages}',
    },
    documents: {
        loading: 'A listar os documentos…',
        failed: 'O compass.http não respondeu com os documentos: {reason}',
        count: { one: '{count} documento, por caminho', other: '{count} documentos, por caminho' },
        pages: 'Páginas de documentos',
    },
    document: {
        loading: 'A ler o documento…',
        failed: 'O compass.http não respondeu com o documento: {reason}',
        updated: 'Atualizado a {date}',
        outline: 'Nesta página',
        backlinks: 'Ligações de entrada',
        forwardLinks: 'Ligações de saída',
        noBacklinks: 'Nada liga para aqui.',
        noForwardLinks: 'Este documento não liga para nenhum outro.',
        backlinksFailed: 'O compass.http não respondeu com o que liga para aqui: {reason}',
        top: 'Início',
        notInView: 'Fora desta vista',
        linkCount: { one: '{count} ligação', other: '{count} ligações' },
        linksFrom: 'Ligações de {title}',
        expandAll: 'Expandir tudo',
        collapseAll: 'Recolher tudo',
        excerptLink: 'Abra o documento de origem para seguir esta ligação',
        headingLink: 'Ligação para este título',
        unresolved: '{link} não é um documento que esta vista contenha.',
        noImage: 'Nenhuma imagem em {path}',
        imageLink: 'Descarrega a imagem {path}',
        imageFailed: 'O compass.http não respondeu com a imagem {path}: {reason}',
    },
    sprint: {
        loading: 'A ler o sprint…',
        failed: 'O compass.http não respondeu com o sprint: {reason}',
        noneStarted: 'Nenhum sprint está STARTED em {environment}. Escolha um acima.',
        picker: 'Sprint',
        day: 'Dia {day}',
        started: 'começou a {date}',
        ends: 'termina a {date}',
        noEnd: 'sem data de fim',
        openPage: 'Abrir a página do sprint',
        views: 'Vistas do sprint',
        board: 'Quadro',
        charts: 'Gráficos',
        backlog: 'Backlog',
        stories: 'Histórias',
        inFlight: 'Em curso',
        blocked: 'Bloqueadas',
        tasksDone: 'Tarefas feitas',
        filter: 'Procurar histórias e tarefas',
        filterLabel: 'Procurar no quadro',
        shown: '{shown} de {total} histórias',
        clear: 'Limpar',
        empty: 'Nada aqui',
        tasks: { one: '{count} tarefa, {done} feita', other: '{count} tarefas, {done} feitas' },
        progress: '{done} de {count} tarefas feitas',
        scenarios: { one: '{count} cenário', other: '{count} cenários' },
        toTest: '{count} por testar',
        tested: 'testado',
        openNotes: { one: '{count} nota aberta', other: '{count} notas abertas' },
    },
    charts: {
        loading: 'A calcular os gráficos…',
        failed: 'O compass.http não respondeu aos gráficos: {reason}',
        velocity: 'Velocidade',
        velocityNote: 'Histórias concluídas em cada sprint do ambiente.',
        velocityTip: {
            one: '{sprint}: {count} história concluída',
            other: '{sprint}: {count} histórias concluídas',
        },
        burnup: 'Burn-up',
        burnupNote:
            'Tarefas concluídas, somadas pelo dia em que cada uma terminou na tabela da sua história, face a todas as tarefas do sprint.',
        burnupTruncated:
            'Tarefas concluídas, somadas pelo dia em que cada uma terminou na tabela da sua história, face a todas as tarefas do sprint. O sprint dura mais de {days} dias; a linha começa em {from}, no total concluído antes dessa data.',
        burnupTip: '{date}: {done} de {scope} tarefas concluídas',
        perDay: 'Tarefas concluídas por dia',
        perDayNote:
            'Tarefas terminadas em cada dia do sprint. Os dias depois de hoje são desenhados em contorno.',
        noStart: 'Este sprint não tem data de início.',
        perDayTruncated:
            'O sprint dura mais de {days} dias; só {days} são desenhados, de {from} a {to}.',
        dayTip: 'Dia {day}, {date}: {done} concluídas',
        dayTipFuture: 'Dia {day}, {date}: {done} concluídas (depois de hoje)',
        byState: 'Tarefas por estado',
        byStateNote: 'Todas as tarefas do sprint, pelo estado que a sua página indica.',
        stateTip: { one: '{state}: {count} tarefa', other: '{state}: {count} tarefas' },
        noneDone: 'Nenhuma tarefa tem ainda data de fim.',
        scopeOf: 'Âmbito {scope}',
        doneAtEnd: '{done} concluídas',
        done: 'Concluídas',
        scope: 'Âmbito',
        table: 'Tabela',
        chart: 'Gráfico',
        sprint: 'Sprint',
        storiesDone: 'Histórias concluídas',
        date: 'Data',
        day: 'Dia',
        tasksDone: 'Tarefas concluídas',
        state: 'Estado',
        tasks: 'Tarefas',
        future: '{done} (futuro)',
        disagree: {
            one: 'As tabelas das histórias e as páginas das tarefas divergem em {count} tarefa.',
            other: 'As tabelas das histórias e as páginas das tarefas divergem em {count} tarefas.',
        },
        leftOut: 'Um gráfico que lê uma das duas fontes deixa a tarefa de fora.',
        kind: {
            row_without_document: 'Uma linha sem página de tarefa ({count}):',
            document_without_row: 'Uma página de tarefa sem linha ({count}):',
            done_without_end_date:
                'Concluída sem data de fim na tabela * Tasks da história ({count}):',
            done_before_start:
                'Concluída antes do início do sprint, o burn-up deixa-a de fora ({count}):',
            row_state_differs: 'O estado da linha não é o da página ({count}):',
        },
        inStory: 'em {story}',
        states: 'linha {row}, página {page}',
        computed:
            'Calculados a pedido a partir do que a sincronização guardou em {synced}; hoje é {today}.',
    },
    backlog: {
        loading: 'A ler o backlog…',
        failed: 'O compass.http não respondeu com o backlog: {reason}',
        bucket: {
            inbox: 'Caixa de entrada',
            next: 'A seguir',
            deferred: 'Adiado',
            discarded: 'Descartado',
        },
        item: 'Item',
        kind: 'Tipo',
        description: 'Descrição',
        updated: 'Atualizado',
        capture: 'Captura',
        story: { one: 'História, {count} tarefa', other: 'História, {count} tarefas' },
        emptyBucket: 'Nada neste cesto.',
    },
    workItem: {
        failed: 'O compass.http não respondeu com o item de trabalho: {reason}',
        testingFailed: 'O compass.http não respondeu com os cenários de teste: {reason}',
        trail: 'Onde se encontra',
        noSprint: 'Em nenhum sprint',
        tasks: 'Tarefas',
        done: '{done} de {count} feitas',
        task: 'Tarefa',
        state: 'Estado',
        start: 'Início',
        end: 'Fim',
        story: 'História',
        branch: 'Ramo',
        pr: 'Pull request',
        blockedOn: 'Bloqueado por',
        none: 'Nenhum',
        scenarios: 'Cenários de teste',
        noStoryScenarios: 'Esta história não tem cenários de teste.',
        noTaskScenarios: 'Nenhum cenário de teste verifica esta tarefa.',
        scenario: 'Cenário',
        verifies: 'Verifica',
        lastRun: 'Última execução',
        notes: 'Notas',
        neverRun: 'Nunca executado',
        run: 'Execução {id}, {outcome}',
        runBy: 'por {tester}, {when}',
        changedSince: 'passos alterados desde então',
    },
    screens: {
        search: {
            title: 'Pesquisa',
            task: 'Search the documents in the browser',
            what: 'a pesquisa enquanto escreve, com excertos, facetas e filtros, cada resultado a abrir o seu documento na secção que correspondeu',
        },
        documents: {
            title: 'Documentos',
            task: 'Read a document in the browser',
            what: 'a vista do documento: os seus metadados, o seu org desenhado no browser, as suas ligações, âncoras, imagens e ligações de entrada',
        },
        sprint: {
            title: 'Sprint',
            task: 'Show the sprint board, its stories and its tasks',
            what: 'o quadro kanban de um sprint, o backlog e as vistas de história e de tarefa',
        },
        testing: {
            title: 'Testes',
            task: 'Run test scenarios with screenshots in the browser',
            what: 'o que precisa de ser testado e o executor de cenários passo a passo com capturas de ecrã',
        },
        graph: {
            title: 'Grafo',
            task: 'Draw the link graph in WebGL',
            what: 'o grafo de ligações por ID do ambiente em WebGL, com pesquisa, um grafo local e as camadas Zettelkasten',
        },
        agent: {
            title: 'Agente',
            task: 'Talk to the compass agent in the browser',
            what: 'um agente compass em llama.cpp que responde a partir dos documentos e os cita',
        },
    },
};

export const ptFlat = catalogueSchema(enFlat).parse(flatten(pt));
