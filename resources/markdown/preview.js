(function () {
    'use strict';

    const content = document.getElementById('content');
    let renderGeneration = 0;
    let mermaidGeneration = 0;
    let currentSourceOffset = 0;

    const alertLabels = {
        note: '注意',
        tip: '提示',
        important: '重要',
        warning: '警告',
        caution: '小心'
    };

    function escapeHtml(text) {
        return String(text)
            .replace(/&/g, '&amp;')
            .replace(/</g, '&lt;')
            .replace(/>/g, '&gt;')
            .replace(/"/g, '&quot;')
            .replace(/'/g, '&#039;');
    }

    function slugify(text) {
        return String(text)
            .trim()
            .toLowerCase()
            .replace(/[^\p{L}\p{N}\s_-]/gu, '')
            .replace(/\s+/g, '-')
            .replace(/-+/g, '-')
            .replace(/^-+|-+$/g, '') || 'section';
    }

    // Math has to be consumed before the sup/sub rules, otherwise TeX like
    // e^{-x^2} is turned into HTML <sup> tags and MathJax cannot parse it.
    function mathPlugin(md) {
        md.inline.ruler.before('emphasis', 'math_inline', function (state, silent) {
            const start = state.pos;
            if (state.src.charCodeAt(start) !== 0x24)
                return false;
            if (state.src.charCodeAt(start + 1) === 0x24)
                return false;
            if (start + 2 >= state.posMax)
                return false;
            const first = state.src[start + 1];
            if (first === ' ' || first === '\n' || first === '\t')
                return false;

            let pos = start + 1;
            while (pos < state.posMax) {
                const ch = state.src[pos];
                if (ch === '\n')
                    return false;
                if (ch === '\\') {
                    pos += 2;
                    continue;
                }
                if (ch === '$')
                    break;
                pos++;
            }
            if (pos >= state.posMax || state.src[pos] !== '$')
                return false;
            if (pos === start + 1)
                return false;
            const last = state.src[pos - 1];
            if (last === ' ' || last === '\\')
                return false;

            if (!silent) {
                const token = state.push('math_inline', 'math', 0);
                token.content = state.src.slice(start + 1, pos);
            }
            state.pos = pos + 1;
            return true;
        });

        md.block.ruler.before('paragraph', 'math_block', function (state, startLine, endLine, silent) {
            const start = state.bMarks[startLine] + state.tShift[startLine];
            const max = state.eMarks[startLine];
            const line = state.src.slice(start, max);
            if (!line.startsWith('$$'))
                return false;

            const rest = line.slice(2);
            let content = '';
            let closeLine = startLine;
            let closed = false;
            const sameLine = rest.indexOf('$$');
            if (sameLine !== -1) {
                content = rest.slice(0, sameLine);
                closed = true;
            } else {
                const lines = [];
                if (rest.trim())
                    lines.push(rest);
                for (let next = startLine + 1; next < endLine; next++) {
                    const lineStart = state.bMarks[next] + state.tShift[next];
                    const lineMax = state.eMarks[next];
                    const text = state.src.slice(lineStart, lineMax);
                    if (text.trim() === '$$') {
                        closeLine = next;
                        closed = true;
                        break;
                    }
                    lines.push(text);
                }
                content = lines.join('\n');
            }
            if (!closed)
                return false;
            if (silent)
                return true;

            const token = state.push('math_block', 'math', 0);
            token.block = true;
            token.content = content.trim();
            token.map = [startLine, closeLine + 1];
            state.line = closeLine + 1;
            return true;
        });

        md.renderer.rules.math_inline = function (tokens, idx) {
            return '<span class="math-inline">\\(' +
                md.utils.escapeHtml(tokens[idx].content) + '\\)</span>';
        };
        md.renderer.rules.math_block = function (tokens, idx) {
            return '<div class="math-display">\\[' +
                md.utils.escapeHtml(tokens[idx].content) + '\\]</div>\n';
        };
    }

    const md = window.markdownit({
        html: true,
        linkify: true,
        breaks: false,
        typographer: false
    });

    if (window.markdownitTaskLists) {
        md.use(window.markdownitTaskLists, { enabled: true });
        md.core.ruler.after('github-task-lists', 'task_line_map', function (state) {
            state.tokens.forEach(function (token) {
                if (token.type !== 'list_item_open' || !token.map)
                    return;
                const classes = (token.attrGet('class') || '').split(/\s+/);
                if (classes.indexOf('task-list-item') !== -1)
                    token.attrSet('data-task-line', String(token.map[0]));
            });
        });
    }
    if (window.markdownitFootnote)
        md.use(window.markdownitFootnote);
    if (window.markdownitDeflist)
        md.use(window.markdownitDeflist);
    if (window.markdownitAbbr)
        md.use(window.markdownitAbbr);
    if (window.markdownitMark)
        md.use(window.markdownitMark);
    if (window.markdownitSub)
        md.use(window.markdownitSub);
    if (window.markdownitSup)
        md.use(window.markdownitSup);
    if (window.markdownitEmoji)
        md.use(window.markdownitEmoji);
    if (window.markdownItAnchor) {
        md.use(window.markdownItAnchor, {
            slugify: slugify,
            permalink: false
        });
    }
    if (window.markdownitContainer) {
        ['note', 'tip', 'important', 'warning', 'caution'].forEach(function (name) {
            md.use(window.markdownitContainer, name, {
                render: function (tokens, idx) {
                    if (tokens[idx].nesting !== 1)
                        return '</div></div>';
                    const info = tokens[idx].info.trim();
                    const custom = info.slice(name.length).trim();
                    const title = custom || alertLabels[name] || name;
                    return '<div class="md-alert md-alert-' + name + '">' +
                        '<div class="md-alert-title">' + escapeHtml(title) + '</div>' +
                        '<div class="md-alert-body">';
                }
            });
        });
    }

    md.use(mathPlugin);

    md.renderer.rules.link_open = function (tokens, idx, options, env, self) {
        const href = tokens[idx].attrGet('href') || '';
        if (href.charAt(0) !== '#' && /^(https?:|mailto:)/i.test(href)) {
            tokens[idx].attrSet('target', '_blank');
            tokens[idx].attrSet('rel', 'noreferrer');
        }
        return self.renderToken(tokens, idx, options);
    };

    function splitFrontMatter(text) {
        if (!text.startsWith('---'))
            return { body: text, offset: 0 };
        const lines = text.split(/\r?\n/);
        if (lines[0].trim() !== '---')
            return { body: text, offset: 0 };
        for (let i = 1; i < lines.length; i++) {
            const line = lines[i].trim();
            if (line !== '---' && line !== '...')
                continue;
            const meta = lines.slice(1, i).join('\n');
            if (!/^\s*[A-Za-z0-9_-]+\s*:/m.test(meta))
                return { body: text, offset: 0 };
            return { body: lines.slice(i + 1).join('\n'), offset: i + 1 };
        }
        return { body: text, offset: 0 };
    }

    function applyGitHubAlerts() {
        content.querySelectorAll('blockquote').forEach(function (quote) {
            const first = quote.querySelector(':scope > p');
            if (!first)
                return;
            const match = first.textContent.match(
                /^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*/i);
            if (!match)
                return;
            const type = match[1].toLowerCase();
            quote.classList.add('md-alert', 'md-alert-' + type);
            first.textContent = first.textContent.slice(match[0].length).trimStart();
            if (!first.textContent) {
                first.remove();
                if (!quote.firstElementChild) {
                    quote.classList.remove('md-alert');
                    return;
                }
            }
            const title = document.createElement('div');
            title.className = 'md-alert-title';
            title.textContent = alertLabels[type] || match[1];
            quote.insertBefore(title, quote.firstChild);
        });
    }

    function applyToc() {
        const marker = Array.from(content.querySelectorAll('p')).find(function (p) {
            return p.textContent.trim() === '[TOC]';
        });
        if (!marker)
            return;

        const headings = Array.from(
            content.querySelectorAll('h1[id],h2[id],h3[id],h4[id],h5[id],h6[id]'));
        if (!headings.length)
            return;

        const nav = document.createElement('nav');
        nav.className = 'md-toc';
        const title = document.createElement('div');
        title.className = 'md-toc-title';
        title.textContent = '目录';

        const list = document.createElement('ul');
        headings.forEach(function (heading) {
            const item = document.createElement('li');
            item.className = 'md-toc-level-' + heading.tagName.toLowerCase();
            const link = document.createElement('a');
            link.href = '#' + heading.id;
            link.textContent = heading.textContent.trim();
            item.appendChild(link);
            list.appendChild(item);
        });

        nav.appendChild(title);
        nav.appendChild(list);
        marker.replaceWith(nav);
    }

    function fixLinks() {
        content.querySelectorAll('a[href]').forEach(function (link) {
            const href = link.getAttribute('href') || '';
            if (href.charAt(0) === '#')
                return;
            if (/^(https?:|mailto:)/i.test(href)) {
                link.setAttribute('target', '_blank');
                link.setAttribute('rel', 'noreferrer');
            } else {
                link.removeAttribute('target');
                link.setAttribute('rel', 'noreferrer');
            }
        });
    }

    function wireTaskLists() {
        content.querySelectorAll('li.task-list-item').forEach(function (item) {
            const checkbox = item.querySelector('input.task-list-item-checkbox');
            if (!checkbox)
                return;
            checkbox.disabled = false;
            checkbox.addEventListener('change', function () {
                const rawLine = Number(item.getAttribute('data-task-line'));
                if (!Number.isFinite(rawLine))
                    return;
                if (window.chrome && window.chrome.webview) {
                    window.chrome.webview.postMessage({
                        type: 'toggle-task',
                        line: rawLine + currentSourceOffset,
                        checked: checkbox.checked
                    });
                }
            });
        });
    }

    function highlightCode() {
        if (!window.hljs)
            return;
        content.querySelectorAll('pre code').forEach(function (block) {
            if (block.classList.contains('language-mermaid'))
                return;
            try {
                window.hljs.highlightElement(block);
            } catch (error) {
                // Unknown languages stay as plain code blocks.
            }
        });
    }

    function decorateCodeBlocks() {
        content.querySelectorAll('pre').forEach(function (pre) {
            const code = pre.querySelector('code');
            if (!code || code.classList.contains('language-mermaid'))
                return;
            if (pre.parentElement && pre.parentElement.classList.contains('code-body'))
                return;

            const wrapper = document.createElement('div');
            wrapper.className = 'code-block';
            pre.parentNode.insertBefore(wrapper, pre);

            const header = document.createElement('div');
            header.className = 'code-header';
            const language = document.createElement('span');
            language.className = 'code-lang';
            const languageMatch = (code.className || '').match(/language-([\w-]+)/);
            language.textContent = languageMatch ? languageMatch[1] : 'text';

            const copy = document.createElement('button');
            copy.type = 'button';
            copy.className = 'code-copy';
            copy.textContent = '复制';
            copy.addEventListener('click', function () {
                const text = code.textContent;
                if (window.chrome && window.chrome.webview) {
                    window.chrome.webview.postMessage({ type: 'copy-code', text: text });
                } else if (navigator.clipboard) {
                    navigator.clipboard.writeText(text);
                }
                copy.textContent = '已复制';
                setTimeout(function () { copy.textContent = '复制'; }, 1200);
            });
            header.appendChild(language);
            header.appendChild(copy);
            wrapper.appendChild(header);

            const body = document.createElement('div');
            body.className = 'code-body';
            const gutter = document.createElement('div');
            gutter.className = 'code-gutter';
            const lines = code.textContent.replace(/\n$/, '').split('\n').length;
            for (let i = 1; i <= lines; i++) {
                const line = document.createElement('span');
                line.textContent = i;
                gutter.appendChild(line);
            }
            body.appendChild(gutter);
            body.appendChild(pre);
            wrapper.appendChild(body);
        });
    }

    function typesetMath(generation, scrollY) {
        if (!window.MathJax || !window.MathJax.typesetPromise
            || !window.MathJax.startup || !window.MathJax.startup.promise) {
            return;
        }
        window.MathJax.startup.promise.then(function () {
            if (generation !== renderGeneration)
                return null;
            return window.MathJax.typesetPromise([content]);
        }).then(function () {
            if (generation === renderGeneration)
                window.scrollTo(0, scrollY);
        }).catch(function (error) {
            console.warn('MathJax typeset failed', error);
        });
    }

    function renderMermaid(generation, scrollY) {
        if (!window.mermaid)
            return;
        const blocks = Array.from(
            content.querySelectorAll('pre > code.language-mermaid'));
        if (!blocks.length)
            return;

        const nodes = blocks.map(function (block) {
            const container = document.createElement('div');
            container.className = 'mermaid';
            container.textContent = block.textContent;
            block.parentElement.replaceWith(container);
            return container;
        });

        const current = ++mermaidGeneration;
        let pending;
        try {
            pending = window.mermaid.run({ nodes: nodes, suppressErrors: true });
        } catch (error) {
            console.warn('Mermaid render failed', error);
            return;
        }
        Promise.resolve(pending).then(function () {
            if (generation === renderGeneration && current === mermaidGeneration)
                window.scrollTo(0, scrollY);
        }).catch(function (error) {
            console.warn('Mermaid render failed', error);
        });
    }

    if (window.mermaid) {
        try {
            window.mermaid.initialize({
                startOnLoad: false,
                theme: 'dark',
                securityLevel: 'strict',
                fontFamily: '"Segoe UI Variable Text", "Microsoft YaHei UI", sans-serif',
                themeVariables: {
                    background: '#10151c',
                    primaryColor: '#1b2430',
                    primaryTextColor: '#d6deda',
                    primaryBorderColor: '#457cbe',
                    lineColor: '#8ab4f8',
                    secondaryColor: '#171c1f',
                    tertiaryColor: '#10151c'
                }
            });
        } catch (error) {
            console.warn('Mermaid init failed', error);
        }
    }

    content.addEventListener('click', function (event) {
        const element = event.target instanceof Element ? event.target : null;
        const link = element ? element.closest('a[href]') : null;
        if (!link)
            return;
        const href = link.getAttribute('href') || '';

        if (href.charAt(0) === '#') {
            event.preventDefault();
            let id = href.slice(1);
            try {
                id = decodeURIComponent(id);
            } catch (error) {
                // Keep the raw fragment if it is not valid percent encoding.
            }
            const target = document.getElementById(id);
            if (target)
                target.scrollIntoView({ block: 'start' });
            return;
        }

        if (/^(https?:|mailto:)/i.test(href))
            return;

        event.preventDefault();
        if (window.chrome && window.chrome.webview) {
            window.chrome.webview.postMessage({ type: 'open-link', href: href });
        } else {
            window.open(href, '_blank');
        }
    });

    window.setPreviewBase = function (baseUrl) {
        let base = document.querySelector('base');
        if (!baseUrl) {
            if (base)
                base.remove();
            return;
        }
        if (!base) {
            base = document.createElement('base');
            document.head.prepend(base);
        }
        base.href = baseUrl;
    };

    window.setPreviewTheme = function (light) {
        const enabled = !!light;
        document.body.classList.toggle('light', enabled);
        const darkLink = document.getElementById('hljs-dark');
        const lightLink = document.getElementById('hljs-light');
        if (darkLink)
            darkLink.disabled = enabled;
        if (lightLink)
            lightLink.disabled = !enabled;
        document.documentElement.style.backgroundColor =
            enabled ? '#ffffff' : '#10151c';
    };

    window.setPreviewFontSize = function (px) {
        const size = Math.max(10, Math.min(28, Number(px) || 14));
        document.body.style.fontSize = size + 'px';
    };

    window.setPreviewWidth = function (px) {
        const width = Number(px) || 0;
        content.style.maxWidth = width > 0 ? width + 'px' : 'none';
    };

    window.prepareHtmlExport = function () {
        if (!window.chrome || !window.chrome.webview)
            return;
        const clone = document.body.cloneNode(true);
        clone.querySelectorAll('script').forEach(function (script) {
            script.remove();
        });
        window.chrome.webview.postMessage({
            type: 'html-export',
            html: clone.innerHTML
        });
    };

    let suppressScrollPost = false;
    let scrollPostPending = false;

    window.setScrollRatio = function (ratio) {
        suppressScrollPost = true;
        const max = Math.max(0,
            document.documentElement.scrollHeight - window.innerHeight);
        const value = Math.max(0, Math.min(1, Number(ratio) || 0));
        window.scrollTo(0, value * max);
        requestAnimationFrame(function () {
            requestAnimationFrame(function () { suppressScrollPost = false; });
        });
    };

    window.addEventListener('scroll', function () {
        if (suppressScrollPost || scrollPostPending)
            return;
        scrollPostPending = true;
        requestAnimationFrame(function () {
            scrollPostPending = false;
            if (suppressScrollPost || !window.chrome || !window.chrome.webview)
                return;
            const max = Math.max(0,
                document.documentElement.scrollHeight - window.innerHeight);
            window.chrome.webview.postMessage({
                type: 'preview-scroll',
                ratio: max > 0 ? window.scrollY / max : 0
            });
        });
    }, { passive: true });

    window.renderMarkdown = function (text) {
        const generation = ++renderGeneration;
        const scrollY = window.scrollY;
        try {
            const parts = splitFrontMatter(String(text || ''));
            currentSourceOffset = parts.offset;
            let html = md.render(parts.body);

            if (window.DOMPurify) {
                html = window.DOMPurify.sanitize(html, {
                    ADD_ATTR: ['target', 'rel', 'id', 'data-task-line'],
                    FORBID_TAGS: ['script', 'iframe', 'object', 'embed', 'form', 'style'],
                    FORBID_ATTR: ['srcdoc']
                });
            }

            content.innerHTML = html;
            fixLinks();
            wireTaskLists();
            applyGitHubAlerts();
            applyToc();
            highlightCode();
            decorateCodeBlocks();
            typesetMath(generation, scrollY);
            renderMermaid(generation, scrollY);
            window.scrollTo(0, scrollY);
        } catch (error) {
            content.innerHTML = '<div class="md-error">Markdown 渲染失败：' +
                escapeHtml(error && error.message ? error.message : String(error)) +
                '</div>';
            console.error(error);
        }
    };

    window.renderMarkdown('');
})();
