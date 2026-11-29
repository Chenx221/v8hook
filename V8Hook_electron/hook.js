(function () {
    function safeLog(msg) {
        if (typeof console !== 'undefined' && console && typeof console.log === 'function') {
            console.log('[Textractor Bridge] ' + msg);
        }
    }
    function safeError(msg, err) {
        if (typeof console !== 'undefined' && console && typeof console.error === 'function') {
            console.error('[Textractor Bridge] ' + msg, err);
        }
    }

    safeLog('Script injected into document context, preparing tracker...');

    if (window.__textractorBridgeInstalled) {
        safeLog('Bridge already active on this window.');
        return;
    }
    window.__textractorBridgeInstalled = true;

    function sendToTextractorBridge(text, type) {
        try {
            const payload = JSON.stringify({
                text: String(text),
                type: type
            });

            if (typeof window.sendToTextractor === 'function') {
                window.sendToTextractor(payload);
            } else if (typeof sendToTextractor === 'function') {
                sendToTextractor(payload);
            }
        } catch (e) {
            safeError('Failed to call native binding:', e);
        }
    }

    // ==================== 防抖收集选项文本 ====================
    let glinkTexts = [];
    let glinkDebounceTimer = null;
    let glinkTextsType = 0x2;

    function flushGlinkTexts() {
        if (glinkTexts.length === 0) return;
        // 合并选项文本，用换行符分隔
        const combined = glinkTexts.join('\n');
        sendToTextractorBridge(combined, glinkTextsType);
        glinkTexts = [];
        glinkDebounceTimer = null;
        glinkTextsType = 0x2; // 复位
    }

    function collectGlinkText(text, type) {
        if (!text) return;
        if (typeof type === 'number') glinkTextsType = type;
        glinkTexts.push(String(text).trim());
        if (glinkDebounceTimer !== null) {
            clearTimeout(glinkDebounceTimer);
        }
        glinkDebounceTimer = setTimeout(flushGlinkTexts, 150); // 150ms 防抖
    }

    // ==================== 3. Electron + React VN ====================
    const VN_TYPE = 4;

    function _findReactFiber(el) {
        if (!el) return null;
        const keys = Object.keys(el);
        for (let i = 0; i < keys.length; i++) {
            const k = keys[i];
            if (k.indexOf('__reactFiber$') === 0 || k.indexOf('__reactInternalInstance$') === 0) {
                return el[k];
            }
        }
        return null;
    }

    const VN_OVERLAY_SEL = '.recollection-overlay, .log-backdrop, .gallery-panel, .gallery-viewer, .va-backdrop';

    function _vnScanOne(el) {
        const fiber = _findReactFiber(el);
        if (!fiber) return null;
        for (let f = fiber; f; f = f.return) {
            for (let h = f.memoizedState; h; h = h.next) {
                const v = h.memoizedState;
                if (!v || typeof v !== 'object' || Array.isArray(v)) continue;
                if (!Object.prototype.hasOwnProperty.call(v, 'textLine')) continue;
                return {
                    line: v.textLine || null,
                    sceneId: (f.memoizedProps && f.memoizedProps.sceneId) || '',
                    cursor: _vnCursor(f)
                };
            }
        }
        return null;
    }

    function _vnCursor(f) {
        let i = 0;
        for (let h = f.memoizedState; h; h = h.next, i++) {
            if (i === 1 && typeof h.memoizedState === 'number') return h.memoizedState;
        }
        return -1;
    }

    function _readVNLine() {
        const nodes = document.querySelectorAll('.text-box');
        let best = null;
        for (let i = 0; i < nodes.length; i++) {
            const el = nodes[i];
            if (!el.isConnected || !el.offsetParent) continue;
            if (el.closest(VN_OVERLAY_SEL)) continue;
            const r = _vnScanOne(el);
            if (r && (!best || r.cursor > best.cursor)) best = r;
        }
        if (best) return best;
        return _vnScanOne(document.querySelector('.scene-player'));
    }

    function _readVNChoices() {
        const els = document.querySelectorAll('.choices .choice-btn');
        if (!els || els.length === 0) return '';
        const out = [];
        for (let i = 0; i < els.length; i++) {
            const t = (els[i].textContent || '').replace(/\s+/g, ' ').trim();
            if (t) out.push(t);
        }
        return out.join('\n');
    }

    const VN_TEXT_SURFACES = [
        { name: 'proto2', sel: '.p2-line' },   // 触摸
        { name: 'touch', sel: '.ta-line' },    // 另一套触摸
        { name: 'day', sel: '.dl-line.now' }   // 聊天
    ];
    const VN_SURFACE_PROBE_SEL = '.p2-line, .ta-line, .dl-line';

    function _surfaceCursor(el) {
        const p = el.parentNode;
        if (!p) return -1;
        return Array.prototype.indexOf.call(p.children, el);
    }

    function _startVNTextHook() {
        if (window.__textractorVNHookStarted) return;
        window.__textractorVNHookStarted = true;

        let lastLine = null;
        let lastOut = '';
        let lastChoiceKey = '';
        const lastSurface = {};

        function tick() {
            try {
                const r = _readVNLine();
                if (r && r.line && typeof r.line.text === 'string' && r.line.text.length > 0) {
                    if (r.line !== lastLine) {
                        lastLine = r.line;
                        let out = r.line.text;
                        if (!r.line.isNarration && r.line.name) {
                            out = r.line.name + '\n' + out;
                        }
                        if (out !== lastOut) {
                            lastOut = out;
                            sendToTextractorBridge(out, VN_TYPE);
                        }
                    }
                }

                for (let i = 0; i < VN_TEXT_SURFACES.length; i++) {
                    const s = VN_TEXT_SURFACES[i];
                    const el = document.querySelector(s.sel);
                    if (!el) {
                        lastSurface[s.name] = '';
                        continue;
                    }
                    const t = (el.textContent || '').trim();
                    if (!t) continue;
                    const k = s.name + '|' + _surfaceCursor(el) + '|' + t;
                    if (k === lastSurface[s.name]) continue;
                    lastSurface[s.name] = k;
                    sendToTextractorBridge(t, VN_TYPE);
                }

                const ck = _readVNChoices();
                if (ck && ck !== lastChoiceKey) {
                    collectGlinkText(ck, VN_TYPE);
                }
                lastChoiceKey = ck;
            } catch (e) {
                safeError('Error during VN textLine tick:', e);
            }
        }

        tick();
        window.__textractorVNTimer = setInterval(tick, 30);
        safeLog('Bridge for Electron/React VN (fiber textLine) installed successfully!');
    }


    (function _probeVN() {
        let tries = 0;
        const timer = setInterval(function () {
            tries++;
            let found = false;
            try {
                found = !!_readVNLine() || !!document.querySelector(VN_SURFACE_PROBE_SEL);
            } catch (e) {
                found = false;
            }
            if (found) {
                clearInterval(timer);
                if (typeof checkInterval !== 'undefined' && checkInterval) {
                    clearInterval(checkInterval);
                }
                _startVNTextHook();
                return;
            }
            if (tries > 7200) {
                clearInterval(timer);
                safeLog('VN probe timeout. This target is not a React VN (type 4).');
            }
        }, 250);
    })();

    var checkCount = 0;
    var checkInterval = setInterval(function () {
        checkCount++;

        // ==================== 1. RPG Maker MV/MZ 支持 ====================
        if (typeof Game_Interpreter !== 'undefined' && Game_Interpreter.prototype) {
            if (!Game_Interpreter.prototype._textractorHooked) {
                Game_Interpreter.prototype._textractorHooked = true;

                var _orig101 = Game_Interpreter.prototype.command101;
                Game_Interpreter.prototype.command101 = function () {
                    var result = _orig101.apply(this, arguments);
                    try {
                        if (typeof $gameMessage !== 'undefined' && $gameMessage && typeof $gameMessage._texts !== 'undefined') {
                            var texts = $gameMessage._texts;
                            if (Array.isArray(texts) && texts.length > 0) {
                                var fullText = texts.join('\n');
                                if ($gameMessage && typeof $gameMessage._speakerName === 'string' && $gameMessage._speakerName.trim().length > 0) {
                                    if ($gameMessage._speakerName !== 'undefined') {
                                        fullText = "[" + $gameMessage._speakerName.trim() + "] " + fullText;
                                    }
                                }

                                let lastText = "";
                                let loopCount = 0;
                                const maxLoops = 5;

                                while (fullText !== lastText && loopCount < maxLoops) {
                                    lastText = fullText;
                                    loopCount++;

                                    if (typeof $dataI18nTexts !== 'undefined' && $dataI18nTexts &&
                                        typeof ConfigManager !== 'undefined' && ConfigManager &&
                                        typeof ConfigManager.language === 'function') {
                                        
                                        var currentLang = ConfigManager.language();
                                        fullText = fullText.replace(/\\I18N\[(\d+)\]/gi, function (match, i18nId) {
                                            var obj = $dataI18nTexts[parseInt(i18nId, 10)];
                                            return (obj && typeof obj[currentLang] === 'string') ? obj[currentLang] : match;
                                        });
                                    }

                                    if (typeof $gameActors !== 'undefined' && $gameActors) {
                                        fullText = fullText.replace(/\\[nN]\[(\d+)\]/g, function (match, actorId) {
                                            var id = parseInt(actorId, 10);
                                            var actor = $gameActors.actor(id);
                                            if (actor) {
                                                var nameStr = (typeof actor.name === 'function') ? actor.name() : actor._name;
                                                return (typeof nameStr === 'string') ? nameStr : match;
                                            }
                                            return match;
                                        });
                                    }

                                    if (typeof $gameVariables !== 'undefined' && $gameVariables) {
                                        fullText = fullText.replace(/\\[vV]\[(\d+)\]/g, function (match, varId) {
                                            var id = parseInt(varId, 10);
                                            var val = $gameVariables.value(id); 
                                            return (val !== undefined && val !== null) ? val : 0;
                                        });
                                    }
                                }

                                fullText = fullText.replace(/\\[cC]\[\d+\]|\\\.|\\SE\[[^\]]*\]|\\[!\^\|<>]/g, '');
                                fullText = fullText.replace(/\\\\n/g, '\n').replace(/\\n/g, '\n');
                                if (fullText.trim().length > 0) {
                                    sendToTextractorBridge(fullText, 0x1);
                                }
                            }
                        }
                    } catch (e) {
                        safeError('Error during processing command101:', e);
                    }
                    return result;
                };

                safeLog('Bridge for RPG Maker installed successfully!');
                clearInterval(checkInterval);
                return;
            }
        }

        // ==================== 2. Tyrano ====================
        if (typeof tyrano !== 'undefined' && tyrano.plugin && tyrano.plugin.kag && tyrano.plugin.kag.tag && tyrano.plugin.kag.tag.text) {
            var textTag = tyrano.plugin.kag.tag.text;
            
            if (!textTag._textractorHooked) {
                textTag._textractorHooked = true;

                // ----- 原有 text 合并逻辑 -----
                var text_sentence = "";
                var needCombine = false;

                var _origShowMessage = textTag.showMessage;
                textTag.showMessage = function (message_str, pm, isVertical) {
                    try {
                        pm = pm || {};
                        var textVal = pm.val !== undefined ? String(pm.val) : String(message_str);

                        if (needCombine) {
                            text_sentence += "\n" + textVal;
                        } else {
                            text_sentence = textVal;
                        }

                        // 预读下一个标签以决定是否需要合并
                        var shouldCombineNext = false;
                        if (this.kag && this.kag.ftag && Array.isArray(this.kag.ftag.array_tag)) {
                            var nextIdx = this.kag.ftag.current_order_index + 1;
                            if (nextIdx < this.kag.ftag.array_tag.length && this.kag.ftag.array_tag[nextIdx]) {
                                var checkName = this.kag.ftag.array_tag[nextIdx].name;
                                var nextcheckName = this.kag.ftag.array_tag[nextIdx+1] ? this.kag.ftag.array_tag[nextIdx+1].name : '';
                                if (
                                    checkName === "text" ||
                                    checkName === "wait" ||
                                    checkName === "r" ||
                                    checkName === "Hxn" ||
                                    checkName === "endmacro" ||
                                    checkName === "ruby" ||
                                    checkName === "glink" ||
                                    checkName === "resetdelay" ||
                                    checkName === "delay"
                                ) {
                                    shouldCombineNext = true;
                                }
                                if(nextcheckName === "_tb_end_text") {
                                    shouldCombineNext = false;
                                }
                            }
                        }

                        needCombine = shouldCombineNext;

                        if (!needCombine) {
                            var finalOutput = text_sentence;

                            var chara_name = "";
                            if (this.kag.stat && this.kag.stat.chara_ptext && typeof $ !== 'undefined') {
                                var nameEl = $("." + this.kag.stat.chara_ptext);
                                if (nameEl.length > 0) {
                                    var rawHtml = nameEl.html();
                                    if (rawHtml && rawHtml.trim() !== "" && rawHtml !== "null" && rawHtml !== "undefined") {
                                        chara_name = nameEl.text().trim();
                                    }
                                }
                            }

                            if (chara_name !== "") {
                                finalOutput = "[" + chara_name + "] " + finalOutput;
                            }

                            finalOutput = finalOutput.replace(/\[[a-zA-Z_]+[^\]]*\]/g, '').trim();

                            if (finalOutput.length > 0) {
                                sendToTextractorBridge(finalOutput, 0x2);
                            }
                        }
                    } catch (e) {
                        safeError('Error during processing Tyrano smart showMessage:', e);
                    }
                    var result = _origShowMessage.apply(this, arguments);
                    return result;
                };

                // ----- 新增 glink 选项收集（防抖发送）-----
                var glinkTag = tyrano.plugin.kag.tag.glink;
                if (glinkTag && !glinkTag._textractorHooked) {
                    glinkTag._textractorHooked = true;
                    var _origGlinkStart = glinkTag.start;
                    glinkTag.start = function(pm) {
                        // 收集选项文本（pm.text 即为显示文字）
                        if (pm && typeof pm.text === 'string' && pm.text.trim().length > 0) {
                            collectGlinkText(pm.text);
                        }
                        // 调用原始 glink.start，确保原有功能正常
                        return _origGlinkStart.apply(this, arguments);
                    };
                    safeLog('Glink hook installed with debounced collection.');
                }

                safeLog('Bridge for TyranoScript (Smart Look-ahead + Glink) installed successfully!');
                clearInterval(checkInterval);
                return;
            }
        }

        // 超时退出
        if (checkCount > 240) {
            clearInterval(checkInterval);
            safeLog('Hook timeout. No supported game engine found on this target.');
        }
    }, 500);
})();