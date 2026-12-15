// World of Cooperation. Install one language only. GPL-3.0.
module.exports = function WorldOfCooperation(controller) {
    const manager = controller && controller.configManager
    if (!manager || typeof manager.getConfig !== "function") return
    const raw = manager.getConfig("HubPageData", false)
    const hub = typeof raw === "string" ? JSON.parse(raw) : raw
    const nodes = children => Array.isArray(children) ? children : children?.$mergearrays
    const pages = nodes(hub?.$datacontext?.do?.children)
    if (!Array.isArray(pages)) return
    const panel = pages.find(node => node?.controller === "category" &&
        nodes(node.children)?.some(tab => tab?.id === "category_featured"))
    if (!panel) return
    const tabs = nodes(panel.children)
    const existing = tabs.findIndex(tab => tab?.id === "category_woc_p29")
    const coop = {
        "id": "category_woc_p29",
        "controller": "categoryitem",
        "view": "menu3.basic.CategoryElement",
        "data": {
            "title": {
                "$if $eq($currentlocaletext,ru)": {
                    "$then": "Кооператив",
                    "$else": {
                        "$if $eq($currentlocaletext,fr)": {
                            "$then": "Coopération",
                            "$else": {
                                "$if $eq($currentlocaletext,it)": {
                                    "$then": "Cooperativa",
                                    "$else": {
                                        "$if $eq($currentlocaletext,de)": {
                                            "$then": "Koop",
                                            "$else": {
                                                "$if $eq($currentlocaletext,es)": {
                                                    "$then": "Cooperativo",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,cn)": {
                                                            "$then": "合作模式",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,tc)": {
                                                                    "$then": "合作模式",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                            "$then": "協力プレイ",
                                                                            "$else": "Co-op"
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            },
            "icon": "challenge"
        },
        "children": [
            {
                "controller": "group",
                "row": 1,
                "nrows": 3,
                "ncols": 10,
                "layoutchildren": true,
                "children": [
                    {
                        "view": "menu3.basic.MenuTileLarge",
                        "id": "woc_host",
                        "row": 0,
                        "col": 0,
                        "nrows": 3,
                        "ncols": 4,
                        "selectable": true,
                        "pressable": true,
                        "data": {
                            "title": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Создать сеанс",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Créer une session",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Crea sessione",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Sitzung erstellen",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Crear sesión",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "创建会话",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "建立連線",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "セッションを作成",
                                                                                            "$else": "Create session"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "header": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Пригласить напарника",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Inviter un partenaire",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Invita un compagno",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Partner einladen",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Invitar a un compañero",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "邀请搭档",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "邀請搭檔",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "パートナーを招待",
                                                                                            "$else": "Invite a partner"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "icon": "arrowright",
                            "image": "$res images/gamemodes/tile_multiplayer_invite.jpg"
                        },
                        "actions": {
                            "accept": {
                                "fire-page-pin": {
                                    "name": "WocP29Hub_host"
                                }
                            },
                            "select": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": [
                                        {
                                            "view": "menu3.basic.HeadlineElement",
                                            "selectable": false,
                                            "pressable": false,
                                            "data": {
                                                "header": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Пригласить напарника",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Inviter un partenaire",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Invita un compagno",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Partner einladen",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Invitar a un compañero",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "邀请搭档",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "邀請搭檔",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "パートナーを招待",
                                                                                                                "$else": "Invite a partner"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "title": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Создать сеанс",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Créer une session",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Crea sessione",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Sitzung erstellen",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Crear sesión",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "创建会话",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "建立連線",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "セッションを作成",
                                                                                                                "$else": "Create session"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "typeicon": "arrowright"
                                            }
                                        }
                                    ]
                                }
                            },
                            "deselect": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": []
                                }
                            }
                        }
                    },
                    {
                        "view": "menu3.basic.MenuTileTall",
                        "id": "woc_join",
                        "row": 0,
                        "col": 4,
                        "nrows": 3,
                        "ncols": 2,
                        "selectable": true,
                        "pressable": true,
                        "data": {
                            "title": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Подключиться",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Rejoindre",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Partecipa",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Beitreten",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Unirse",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "加入会话",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "加入連線",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "セッションに参加",
                                                                                            "$else": "Join session"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "header": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Код или IP",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Code ou IP",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Codice o IP",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Code oder IP",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Código o IP",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "代码或 IP",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "代碼或 IP",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "コードまたはIP",
                                                                                            "$else": "Code or IP"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "icon": "location",
                            "image": "$res images/gamemodes/tile_multiplayer_matchmaking.jpg"
                        },
                        "actions": {
                            "accept": {
                                "fire-page-pin": {
                                    "name": "WocP29Hub_join"
                                }
                            },
                            "select": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": [
                                        {
                                            "view": "menu3.basic.HeadlineElement",
                                            "selectable": false,
                                            "pressable": false,
                                            "data": {
                                                "header": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Код или IP",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Code ou IP",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Codice o IP",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Code oder IP",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Código o IP",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "代码或 IP",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "代碼或 IP",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "コードまたはIP",
                                                                                                                "$else": "Code or IP"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "title": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Подключиться",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Rejoindre",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Partecipa",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Beitreten",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Unirse",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "加入会话",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "加入連線",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "セッションに参加",
                                                                                                                "$else": "Join session"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "typeicon": "location"
                                            }
                                        }
                                    ]
                                }
                            },
                            "deselect": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": []
                                }
                            }
                        }
                    },
                    {
                        "view": "menu3.basic.MenuTileSmall",
                        "id": "woc_play",
                        "row": 0,
                        "col": 6,
                        "nrows": 1.5,
                        "ncols": 2,
                        "selectable": true,
                        "pressable": true,
                        "data": {
                            "title": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Мой сеанс",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Ma session",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Sessione",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Sitzung",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Mi sesión",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "我的会话",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "我的連線",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "マイセッション",
                                                                                            "$else": "My session"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "header": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Команда",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Équipe",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Squadra",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,es)": {
                                                            "$then": "Equipo",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,cn)": {
                                                                    "$then": "小队",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                            "$then": "小隊",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                    "$then": "チーム",
                                                                                    "$else": "Team"
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "icon": "profile",
                            "image": "$res images/gamemodes/presets/tile_invite_category.jpg"
                        },
                        "actions": {
                            "accept": {
                                "show-modal": {
                                    "config": {
                                        "view": "menu3.modal.ModalDialogGeneric",
                                        "buttons": [
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Сеанс и бот",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Session et bot",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Sessione e bot",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Sitzung und Bot",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Sesión y bot",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "会话与机器人",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "連線與機器人",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "セッションとボット",
                                                                                                                "$else": "Session and bot"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Пригласить напарника",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Inviter un partenaire",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Invita compagno",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Partner einladen",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Invitar compañero",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "邀请搭档",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "邀請搭檔",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "パートナーを招待",
                                                                                                                "$else": "Invite partner"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Команды группы",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Actions d’équipe",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Azioni di squadra",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Teamaktionen",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Acciones de equipo",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "小队行动",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "小隊行動",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "チーム操作",
                                                                                                                "$else": "Team actions"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Закрыть сеанс",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Fermer la session",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Chiudi sessione",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Sitzung beenden",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Cerrar sesión",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "结束会话",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "結束連線",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "セッションを終了",
                                                                                                                "$else": "End session"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Назад",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Retour",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Indietro",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Zurück",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Volver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "返回",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "返回",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "戻る",
                                                                                                                "$else": "Back"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "type": "cancel"
                                            }
                                        ],
                                        "data": {
                                            "title": {
                                                "$if $eq($currentlocaletext,ru)": {
                                                    "$then": "Мой сеанс",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,fr)": {
                                                            "$then": "Ma session",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,it)": {
                                                                    "$then": "Sessione",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,de)": {
                                                                            "$then": "Sitzung",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                    "$then": "Mi sesión",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                            "$then": "我的会话",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                    "$then": "我的連線",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                            "$then": "マイセッション",
                                                                                                            "$else": "My session"
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            },
                                            "description": {
                                                "$if $eq($currentlocaletext,ru)": {
                                                    "$then": "Проверьте связь или подготовьтесь к старту.",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,fr)": {
                                                            "$then": "Vérifiez la connexion ou préparez-vous à deux.",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,it)": {
                                                                    "$then": "Controlla la connessione o preparati con il tuo compagno.",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,de)": {
                                                                            "$then": "Prüft die Verbindung oder bereitet euch gemeinsam vor.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                    "$then": "Comprueba la conexión o preparaos para la misión.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                            "$then": "检查连接或一起准备任务。",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                    "$then": "檢查連線或一起準備任務。",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                            "$then": "接続を確認し、パートナーと準備を整えましょう。",
                                                                                                            "$else": "Check the connection or get ready together."
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    },
                                    "onbutton": [
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Сведения о сеансе",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Détails de la session",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Dettagli sessione",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Sitzungsdetails",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Detalles de sesión",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "会话详情",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "連線詳細資料",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "セッションの詳細",
                                                                                                                            "$else": "Session details"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Добавить бота",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Ajouter ECHO",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Aggiungi ECHO",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "ECHO hinzufügen",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Añadir a ECHO",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "添加测试机器人",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "新增測試機器人",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "テストボットを追加",
                                                                                                                            "$else": "Add test bot"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Убрать бота",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Retirer ECHO",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Rimuovi ECHO",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "ECHO entfernen",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Quitar a ECHO",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "移除测试机器人",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "移除測試機器人",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "テストボットを削除",
                                                                                                                            "$else": "Remove test bot"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Назад",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Retour",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Indietro",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Zurück",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Volver",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "返回",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "返回",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "戻る",
                                                                                                                            "$else": "Back"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Сеанс и бот",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Session et bot",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Sessione e bot",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Sitzung und Bot",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Sesión y bot",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "会话与机器人",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "連線與機器人",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "セッションとボット",
                                                                                                                        "$else": "Session and bot"
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        },
                                                        "description": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Добавьте ECHO в одиночной игре. Команды в чате F5 — /stay, /follow, /mark и /down.",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Lancez ECHO en solo. F5 pour /stay, /follow, /mark et /down.",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Avvia ECHO in solitaria. Premi F5 per /stay, /follow, /mark e /down.",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "ECHO im Solospiel starten. F5 für /stay, /follow, /mark und /down.",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Inicia ECHO en solitario. Usa F5 para /stay, /follow, /mark y /down.",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "单人游戏中启动 ECHO。按 F5 输入 /stay、/follow、/mark 或 /down。",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "單人遊戲中啟動 ECHO。按 F5 輸入 /stay、/follow、/mark 或 /down。",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "ソロでECHOを追加。F5で /stay、/follow、/mark、/down を入力します。",
                                                                                                                        "$else": "Start ECHO in solo play. Use F5 for /stay, /follow, /mark and /down."
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_play"
                                                        }
                                                    },
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_addbot"
                                                        }
                                                    },
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_removebot"
                                                        }
                                                    }
                                                ]
                                            }
                                        },
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Копировать локальный IP",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Copier l’adresse locale",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Copia indirizzo LAN",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "LAN-Adresse kopieren",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Copiar dirección LAN",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "复制局域网地址",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "複製區域網路位址",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "LANアドレスをコピー",
                                                                                                                            "$else": "Copy LAN address"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Копировать код сеанса",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Copier le code",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Copia codice relay",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Relay-Code kopieren",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Copiar código de sesión",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "复制中继代码",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "複製中繼代碼",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "中継コードをコピー",
                                                                                                                            "$else": "Copy relay code"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Пригласить через Steam",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Inviter via Steam",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Invita tramite Steam",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Über Steam einladen",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Invitar por Steam",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "通过 Steam 邀请",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "透過 Steam 邀請",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "Steamで招待",
                                                                                                                            "$else": "Invite via Steam"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Назад",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Retour",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Indietro",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Zurück",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Volver",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "返回",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "返回",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "戻る",
                                                                                                                            "$else": "Back"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Пригласить напарника",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Inviter un partenaire",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Invita compagno",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Partner einladen",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Invitar compañero",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "邀请搭档",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "邀請搭檔",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "パートナーを招待",
                                                                                                                        "$else": "Invite partner"
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        },
                                                        "description": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Приглашения доступны хосту.",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Seul l’hôte peut envoyer une invitation.",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Solo l’host può inviare un invito.",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Nur der Host kann einladen.",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Solo el anfitrión puede enviar invitaciones.",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "只有主机可以邀请搭档。",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "只有房主能發送邀請。",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "ホストのみ招待を送れます。",
                                                                                                                        "$else": "Only the host can send an invitation."
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_lan"
                                                        }
                                                    },
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_copy"
                                                        }
                                                    },
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_invite"
                                                        }
                                                    }
                                                ]
                                            }
                                        },
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Состояние связи",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "État de la connexion",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Stato connessione",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Verbindungsstatus",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Estado de la conexión",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "连接状态",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "連線狀態",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "接続状況",
                                                                                                                            "$else": "Connection status"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Проверить готовность",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Vérifier la disponibilité",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Verifica disponibilità",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Bereitschaft prüfen",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Comprobar preparación",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "确认准备状态",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "確認準備狀態",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "準備確認",
                                                                                                                            "$else": "Ready check"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Обратный отсчёт",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Compte à rebours",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Conto alla rovescia",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                            "$then": "Cuenta atrás",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                    "$then": "倒计时",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                            "$then": "倒數計時",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                    "$then": "カウントダウン",
                                                                                                                    "$else": "Countdown"
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Назад",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Retour",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Indietro",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Zurück",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Volver",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "返回",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "返回",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "戻る",
                                                                                                                            "$else": "Back"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Команды группы",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Actions d’équipe",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Azioni di squadra",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Teamaktionen",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Acciones de equipo",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "小队行动",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "小隊行動",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "チーム操作",
                                                                                                                        "$else": "Team actions"
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        },
                                                        "description": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Согласуйте действия с напарником.",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Coordonnez-vous avec votre partenaire.",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Coordinati con il tuo compagno.",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Stimmt euch im Team ab.",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Coordínate con tu compañero.",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "与搭档协调行动。",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "與搭檔協調行動。",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "パートナーと連携します。",
                                                                                                                        "$else": "Coordinate with your partner."
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_status"
                                                        }
                                                    },
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_ready"
                                                        }
                                                    },
                                                    {
                                                        "fire-page-pin": {
                                                            "name": "WocP29Hub_countdown"
                                                        }
                                                    }
                                                ]
                                            }
                                        },
                                        {
                                            "fire-page-pin": {
                                                "name": "WocP29Hub_leave"
                                            }
                                        }
                                    ]
                                }
                            },
                            "select": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": [
                                        {
                                            "view": "menu3.basic.HeadlineElement",
                                            "selectable": false,
                                            "pressable": false,
                                            "data": {
                                                "header": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Команда",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Équipe",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Squadra",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                "$then": "Equipo",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                        "$then": "小队",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                "$then": "小隊",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                        "$then": "チーム",
                                                                                                        "$else": "Team"
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "title": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Мой сеанс",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Ma session",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Sessione",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Sitzung",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Mi sesión",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "我的会话",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "我的連線",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "マイセッション",
                                                                                                                "$else": "My session"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "typeicon": "profile"
                                            }
                                        }
                                    ]
                                }
                            },
                            "deselect": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": []
                                }
                            }
                        }
                    },
                    {
                        "view": "menu3.basic.MenuTileSmall",
                        "id": "woc_mission",
                        "row": 1.5,
                        "col": 6,
                        "nrows": 1.5,
                        "ncols": 2,
                        "selectable": true,
                        "pressable": true,
                        "data": {
                            "title": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Задание",
                                    "$else": {
                                        "$if $eq($currentlocaletext,it)": {
                                            "$then": "Missione",
                                            "$else": {
                                                "$if $eq($currentlocaletext,es)": {
                                                    "$then": "Misión",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,cn)": {
                                                            "$then": "任务",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,tc)": {
                                                                    "$then": "任務",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                            "$then": "ミッション",
                                                                            "$else": "Mission"
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "header": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Прогресс",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Progression",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Progressi",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Fortschritt",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Progreso",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "进度",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "進度",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "進行状況",
                                                                                            "$else": "Progress"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "icon": "location",
                            "image": "$res images/woc/mission.png"
                        },
                        "actions": {
                            "accept": {
                                "fire-page-pin": {
                                    "name": "WocP29Hub_mission"
                                }
                            },
                            "select": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": [
                                        {
                                            "view": "menu3.basic.HeadlineElement",
                                            "selectable": false,
                                            "pressable": false,
                                            "data": {
                                                "header": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Прогресс",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Progression",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Progressi",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Fortschritt",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Progreso",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "进度",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "進度",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "進行状況",
                                                                                                                "$else": "Progress"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "title": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Задание",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,it)": {
                                                                "$then": "Missione",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,es)": {
                                                                        "$then": "Misión",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                "$then": "任务",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                        "$then": "任務",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                "$then": "ミッション",
                                                                                                "$else": "Mission"
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "typeicon": "location"
                                            }
                                        }
                                    ]
                                }
                            },
                            "deselect": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": []
                                }
                            }
                        }
                    },
                    {
                        "view": "menu3.basic.MenuTileSmall",
                        "id": "woc_settings",
                        "row": 0,
                        "col": 8,
                        "nrows": 1.5,
                        "ncols": 2,
                        "selectable": true,
                        "pressable": true,
                        "data": {
                            "title": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Настройки",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Réglages",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Opzioni",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Optionen",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Ajustes",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "设置",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "設定",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "設定",
                                                                                            "$else": "Settings"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "header": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Кооператив",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Coopération",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Cooperativa",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Koop",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Cooperativo",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "合作模式",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "合作模式",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "協力プレイ",
                                                                                            "$else": "Co-op"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "icon": "settings",
                            "image": "$res images/gamemodes/briefing_ghostmode.jpg"
                        },
                        "actions": {
                            "accept": {
                                "show-modal": {
                                    "config": {
                                        "view": "menu3.modal.ModalDialogGeneric",
                                        "buttons": [
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Совместная игра",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Jouer ensemble",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Gioca insieme",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Zusammenspiel",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Jugar juntos",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "共同游戏",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "一起遊玩",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "協力プレイ",
                                                                                                                "$else": "Playing together"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Интерфейс и приватность",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "ATH et confidentialité",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "HUD e privacy",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "HUD und Datenschutz",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "HUD y privacidad",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "界面与隐私",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "介面與隱私",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "HUDとプライバシー",
                                                                                                                "$else": "HUD and privacy"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Все настройки",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Tous les réglages",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Tutte le opzioni",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Alle Einstellungen",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Todos los ajustes",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "全部设置",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "所有設定",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "すべての設定",
                                                                                                                "$else": "All settings"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Назад",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Retour",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Indietro",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Zurück",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Volver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "返回",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "返回",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "戻る",
                                                                                                                "$else": "Back"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "type": "cancel"
                                            }
                                        ],
                                        "data": {
                                            "title": {
                                                "$if $eq($currentlocaletext,ru)": {
                                                    "$then": "Настройки кооператива",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,fr)": {
                                                            "$then": "Réglages de coopération",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,it)": {
                                                                    "$then": "Opzioni cooperative",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,de)": {
                                                                            "$then": "Koop-Einstellungen",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                    "$then": "Ajustes cooperativos",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                            "$then": "合作设置",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                    "$then": "合作設定",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                            "$then": "協力プレイ設定",
                                                                                                            "$else": "Co-op settings"
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            },
                                            "description": {
                                                "$if $eq($currentlocaletext,ru)": {
                                                    "$then": "Изменения действуют на этом компьютере.",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,fr)": {
                                                            "$then": "Ces réglages s’appliquent à ce PC.",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,it)": {
                                                                    "$then": "Queste opzioni si applicano a questo PC.",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,de)": {
                                                                            "$then": "Diese Änderungen gelten für diesen PC.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                    "$then": "Los cambios se aplican en este PC.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                            "$then": "更改仅应用于此电脑。",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                    "$then": "變更僅適用於這台電腦。",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                            "$then": "変更はこのPCにのみ適用されます。",
                                                                                                            "$else": "Changes apply on this PC."
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    },
                                    "onbutton": [
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Загрузка за хостом",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Suivre l’hôte",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Segui l’host",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Host folgen",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Seguir al anfitrión",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "跟随主机",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "跟隨房主",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "ホストに追従",
                                                                                                                            "$else": "Follow the host"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Ожидание напарника",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Attendre le partenaire",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Attendi compagno",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Auf Partner warten",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Esperar al compañero",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "等待搭档",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "等待搭檔",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "パートナーを待つ",
                                                                                                                            "$else": "Wait for partner"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Переподключение",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Reconnexion auto",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Riconnessione auto",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Automatisch neu verbinden",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Reconexión automática",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "自动重连",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "自動重新連線",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "自動再接続",
                                                                                                                            "$else": "Auto reconnect"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Назад",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Retour",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Indietro",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Zurück",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Volver",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "返回",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "返回",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "戻る",
                                                                                                                            "$else": "Back"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Совместная игра",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Jouer ensemble",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Gioca insieme",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Zusammenspiel",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Jugar juntos",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "共同游戏",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "一起遊玩",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "協力プレイ",
                                                                                                                        "$else": "Playing together"
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        },
                                                        "description": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Загрузка задания и связь",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Démarrage et connexion",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Avvio e connessione",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Missionsstart und Verbindung",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Inicio de misión y conexión",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "任务开始与连接",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "任務開始與連線",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "ミッション開始と接続",
                                                                                                                        "$else": "Mission start and connection"
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Включить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Activer",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Attiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Ein",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Activar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "开启",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "開啟",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オン",
                                                                                                                                        "$else": "On"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Выключить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Désactiver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Disattiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Aus",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Desactivar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "关闭",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "關閉",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オフ",
                                                                                                                                        "$else": "Off"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Назад",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Retour",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Indietro",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Zurück",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Volver",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "返回",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "返回",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "戻る",
                                                                                                                                        "$else": "Back"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Загрузка за хостом",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Suivre l’hôte",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Segui l’host",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Host folgen",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Seguir al anfitrión",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "跟随主机",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "跟隨房主",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "ホストに追従",
                                                                                                                                    "$else": "Follow the host"
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    },
                                                                    "description": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Попытаться открыть задание хоста. Если меню осталось открытым, выберите задание вручную.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Rejoindre la mission de l’hôte. Si le menu reste ouvert, choisissez-la manuellement.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Segui la missione dell’host. Se il menu resta aperto, selezionala a mano.",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Die Mission des Hosts öffnen. Bleibt das Menü offen, wähle sie manuell.",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Abre la misión del anfitrión. Si el menú sigue abierto, elígela manualmente.",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "尝试进入主机开始的任务。如果菜单未关闭，请手动选择任务。",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "嘗試加入房主啟動的任務。若選單仍開啟，請手動選擇任務。",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "ホストが開始したミッションに参加します。画面が変わらない場合は手動で選択してください。",
                                                                                                                                    "$else": "Try to open the mission the host starts. If the menu stays open, select it manually."
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "onbutton": [
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_follow_on"
                                                                    }
                                                                },
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_follow_off"
                                                                    }
                                                                }
                                                            ]
                                                        }
                                                    },
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Включить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Activer",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Attiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Ein",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Activar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "开启",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "開啟",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オン",
                                                                                                                                        "$else": "On"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Выключить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Désactiver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Disattiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Aus",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Desactivar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "关闭",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "關閉",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オフ",
                                                                                                                                        "$else": "Off"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Назад",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Retour",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Indietro",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Zurück",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Volver",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "返回",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "返回",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "戻る",
                                                                                                                                        "$else": "Back"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Ожидание напарника",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Attendre le partenaire",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Attendi compagno",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Auf Partner warten",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Esperar al compañero",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "等待搭档",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "等待搭檔",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "パートナーを待つ",
                                                                                                                                    "$else": "Wait for partner"
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    },
                                                                    "description": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Ждать до 90 секунд, пока напарник загружает задание.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Attendre jusqu’à 90 secondes le chargement du partenaire.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Attendi fino a 90 secondi il caricamento del compagno.",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Bis zu 90 Sekunden warten, bis der Partner geladen hat.",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Espera hasta 90 segundos a que tu compañero cargue la misión.",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "最多等待搭档加载任务 90 秒。",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "最多等候搭檔載入任務 90 秒。",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "パートナーの読み込みを最大90秒待ちます。",
                                                                                                                                    "$else": "Wait up to 90 seconds for your partner to load the mission."
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "onbutton": [
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_wait_on"
                                                                    }
                                                                },
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_wait_off"
                                                                    }
                                                                }
                                                            ]
                                                        }
                                                    },
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Включить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Activer",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Attiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Ein",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Activar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "开启",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "開啟",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オン",
                                                                                                                                        "$else": "On"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Выключить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Désactiver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Disattiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Aus",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Desactivar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "关闭",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "關閉",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オフ",
                                                                                                                                        "$else": "Off"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Назад",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Retour",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Indietro",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Zurück",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Volver",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "返回",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "返回",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "戻る",
                                                                                                                                        "$else": "Back"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Переподключение",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Reconnexion auto",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Riconnessione auto",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Automatisch neu verbinden",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Reconexión automática",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "自动重连",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "自動重新連線",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "自動再接続",
                                                                                                                                    "$else": "Auto reconnect"
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    },
                                                                    "description": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Восстанавливать связь после разрыва.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Se reconnecter après une déconnexion.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Prova a riconnetterti dopo una disconnessione.",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Nach einem Abbruch erneut verbinden.",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Vuelve a conectarte si se pierde la conexión.",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "断线后尝试重新连接。",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "斷線後嘗試重新連線。",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "切断後に再接続を試みます。",
                                                                                                                                    "$else": "Try to rejoin after a connection loss."
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "onbutton": [
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_auto_on"
                                                                    }
                                                                },
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_auto_off"
                                                                    }
                                                                }
                                                            ]
                                                        }
                                                    }
                                                ]
                                            }
                                        },
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Панель кооператива",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "ATH coopératif",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "HUD cooperativo",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Koop-HUD",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "HUD cooperativo",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "合作界面",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "合作介面",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "協力プレイHUD",
                                                                                                                            "$else": "Co-op HUD"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Карта группы",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Carte d’équipe",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Mappa squadra",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Teamkarte",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Mapa de equipo",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "小队地图",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "小隊地圖",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "チームマップ",
                                                                                                                            "$else": "Team map"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Режим стримера",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Mode streamer",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Modalità streamer",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Streaming-Modus",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Modo streamer",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "直播模式",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "直播模式",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "配信モード",
                                                                                                                            "$else": "Streamer mode"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": {
                                                                "$if $eq($currentlocaletext,ru)": {
                                                                    "$then": "Назад",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,fr)": {
                                                                            "$then": "Retour",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,it)": {
                                                                                    "$then": "Indietro",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,de)": {
                                                                                            "$then": "Zurück",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,es)": {
                                                                                                    "$then": "Volver",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                                                            "$then": "返回",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                                                    "$then": "返回",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                                                            "$then": "戻る",
                                                                                                                            "$else": "Back"
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Интерфейс и приватность",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "ATH et confidentialité",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "HUD e privacy",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "HUD und Datenschutz",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "HUD y privacidad",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "界面与隐私",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "介面與隱私",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "HUDとプライバシー",
                                                                                                                        "$else": "HUD and privacy"
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        },
                                                        "description": {
                                                            "$if $eq($currentlocaletext,ru)": {
                                                                "$then": "Выберите, что показывать на экране.",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                        "$then": "Choisissez les éléments à afficher.",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                "$then": "Scegli cosa mostrare a schermo.",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                        "$then": "Wähle die sichtbaren Elemente.",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                "$then": "Elige qué mostrar en pantalla.",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                        "$then": "选择屏幕上显示的内容。",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                "$then": "選擇畫面顯示的內容。",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                        "$then": "画面に表示する項目を選択します。",
                                                                                                                        "$else": "Choose what appears on screen."
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Включить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Activer",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Attiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Ein",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Activar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "开启",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "開啟",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オン",
                                                                                                                                        "$else": "On"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Выключить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Désactiver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Disattiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Aus",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Desactivar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "关闭",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "關閉",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オフ",
                                                                                                                                        "$else": "Off"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Назад",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Retour",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Indietro",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Zurück",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Volver",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "返回",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "返回",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "戻る",
                                                                                                                                        "$else": "Back"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Панель кооператива",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "ATH coopératif",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "HUD cooperativo",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Koop-HUD",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "HUD cooperativo",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "合作界面",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "合作介面",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "協力プレイHUD",
                                                                                                                                    "$else": "Co-op HUD"
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    },
                                                                    "description": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Показывать состояние напарника и связи.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Afficher le partenaire et l’état de la connexion.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Mostra il compagno e lo stato della connessione.",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Partner und Verbindungsstatus anzeigen.",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Muestra a tu compañero y el estado de conexión.",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "显示搭档和连接状态。",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "顯示搭檔與連線狀態。",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "パートナーと接続状況を表示します。",
                                                                                                                                    "$else": "Show partner and connection status."
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "onbutton": [
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_hud_on"
                                                                    }
                                                                },
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_hud_off"
                                                                    }
                                                                }
                                                            ]
                                                        }
                                                    },
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Включить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Activer",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Attiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Ein",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Activar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "开启",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "開啟",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オン",
                                                                                                                                        "$else": "On"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Выключить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Désactiver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Disattiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Aus",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Desactivar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "关闭",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "關閉",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オフ",
                                                                                                                                        "$else": "Off"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Назад",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Retour",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Indietro",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Zurück",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Volver",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "返回",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "返回",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "戻る",
                                                                                                                                        "$else": "Back"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Карта группы",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Carte d’équipe",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Mappa squadra",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Teamkarte",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Mapa de equipo",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "小队地图",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "小隊地圖",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "チームマップ",
                                                                                                                                    "$else": "Team map"
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    },
                                                                    "description": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Показывать карту группы во время задания.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Afficher la carte d’équipe en mission.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Mostra la mappa di squadra in missione.",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Teamkarte in der Mission anzeigen.",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Muestra el mapa de equipo en la misión.",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "在任务中显示小队地图。",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "在任務中顯示小隊地圖。",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "ミッション中にチームマップを表示します。",
                                                                                                                                    "$else": "Show the team map during a mission."
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "onbutton": [
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_radar_on"
                                                                    }
                                                                },
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_radar_off"
                                                                    }
                                                                }
                                                            ]
                                                        }
                                                    },
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Включить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Activer",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Attiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Ein",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Activar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "开启",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "開啟",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オン",
                                                                                                                                        "$else": "On"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Выключить",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Désactiver",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Disattiva",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Aus",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Desactivar",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "关闭",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "關閉",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "オフ",
                                                                                                                                        "$else": "Off"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": {
                                                                            "$if $eq($currentlocaletext,ru)": {
                                                                                "$then": "Назад",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,fr)": {
                                                                                        "$then": "Retour",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,it)": {
                                                                                                "$then": "Indietro",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,de)": {
                                                                                                        "$then": "Zurück",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,es)": {
                                                                                                                "$then": "Volver",
                                                                                                                "$else": {
                                                                                                                    "$if $eq($currentlocaletext,cn)": {
                                                                                                                        "$then": "返回",
                                                                                                                        "$else": {
                                                                                                                            "$if $eq($currentlocaletext,tc)": {
                                                                                                                                "$then": "返回",
                                                                                                                                "$else": {
                                                                                                                                    "$if $eq($currentlocaletext,jp)": {
                                                                                                                                        "$then": "戻る",
                                                                                                                                        "$else": "Back"
                                                                                                                                    }
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        },
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Режим стримера",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Mode streamer",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Modalità streamer",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Streaming-Modus",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Modo streamer",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "直播模式",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "直播模式",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "配信モード",
                                                                                                                                    "$else": "Streamer mode"
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    },
                                                                    "description": {
                                                                        "$if $eq($currentlocaletext,ru)": {
                                                                            "$then": "Скрывать коды и адреса в интерфейсе кооператива.",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,fr)": {
                                                                                    "$then": "Masquer les codes et les adresses dans l’ATH coopératif.",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,it)": {
                                                                                            "$then": "Nascondi codici e indirizzi nell’interfaccia cooperativa.",
                                                                                            "$else": {
                                                                                                "$if $eq($currentlocaletext,de)": {
                                                                                                    "$then": "Sitzungscodes und Adressen im Koop-Menü ausblenden.",
                                                                                                    "$else": {
                                                                                                        "$if $eq($currentlocaletext,es)": {
                                                                                                            "$then": "Oculta los códigos y las direcciones en la interfaz cooperativa.",
                                                                                                            "$else": {
                                                                                                                "$if $eq($currentlocaletext,cn)": {
                                                                                                                    "$then": "隐藏合作界面中的会话代码和地址。",
                                                                                                                    "$else": {
                                                                                                                        "$if $eq($currentlocaletext,tc)": {
                                                                                                                            "$then": "隱藏合作介面中的連線代碼和位址。",
                                                                                                                            "$else": {
                                                                                                                                "$if $eq($currentlocaletext,jp)": {
                                                                                                                                    "$then": "協力画面でセッションコードとアドレスを隠します。",
                                                                                                                                    "$else": "Mask session codes and addresses in the co-op interface."
                                                                                                                                }
                                                                                                                            }
                                                                                                                        }
                                                                                                                    }
                                                                                                                }
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            },
                                                            "onbutton": [
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_stream_on"
                                                                    }
                                                                },
                                                                {
                                                                    "fire-page-pin": {
                                                                        "name": "WocP29Hub_stream_off"
                                                                    }
                                                                }
                                                            ]
                                                        }
                                                    }
                                                ]
                                            }
                                        },
                                        {
                                            "fire-page-pin": {
                                                "name": "WocP29Hub_settings"
                                            }
                                        }
                                    ]
                                }
                            },
                            "select": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": [
                                        {
                                            "view": "menu3.basic.HeadlineElement",
                                            "selectable": false,
                                            "pressable": false,
                                            "data": {
                                                "header": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Кооператив",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Coopération",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Cooperativa",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Koop",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Cooperativo",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "合作模式",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "合作模式",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "協力プレイ",
                                                                                                                "$else": "Co-op"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "title": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Настройки",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Réglages",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Opzioni",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Optionen",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Ajustes",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "设置",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "設定",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "設定",
                                                                                                                "$else": "Settings"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "typeicon": "settings"
                                            }
                                        }
                                    ]
                                }
                            },
                            "deselect": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": []
                                }
                            }
                        }
                    },
                    {
                        "view": "menu3.basic.MenuTileSmall",
                        "id": "woc_controls",
                        "row": 1.5,
                        "col": 8,
                        "nrows": 1.5,
                        "ncols": 2,
                        "selectable": true,
                        "pressable": true,
                        "data": {
                            "title": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Управление",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Commandes",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Comandi",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Steuerung",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Controles",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "操作",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "操作",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "操作設定",
                                                                                            "$else": "Controls"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "header": {
                                "$if $eq($currentlocaletext,ru)": {
                                    "$then": "Клавиши",
                                    "$else": {
                                        "$if $eq($currentlocaletext,fr)": {
                                            "$then": "Touches",
                                            "$else": {
                                                "$if $eq($currentlocaletext,it)": {
                                                    "$then": "Tasti",
                                                    "$else": {
                                                        "$if $eq($currentlocaletext,de)": {
                                                            "$then": "Tasten",
                                                            "$else": {
                                                                "$if $eq($currentlocaletext,es)": {
                                                                    "$then": "Teclas",
                                                                    "$else": {
                                                                        "$if $eq($currentlocaletext,cn)": {
                                                                            "$then": "按键",
                                                                            "$else": {
                                                                                "$if $eq($currentlocaletext,tc)": {
                                                                                    "$then": "按鍵",
                                                                                    "$else": {
                                                                                        "$if $eq($currentlocaletext,jp)": {
                                                                                            "$then": "キー割り当て",
                                                                                            "$else": "Bindings"
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            },
                            "icon": "settings",
                            "image": "$res images/woc/controls.png"
                        },
                        "actions": {
                            "accept": {
                                "fire-page-pin": {
                                    "name": "WocP29Hub_controls"
                                }
                            },
                            "select": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": [
                                        {
                                            "view": "menu3.basic.HeadlineElement",
                                            "selectable": false,
                                            "pressable": false,
                                            "data": {
                                                "header": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Клавиши",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Touches",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Tasti",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Tasten",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Teclas",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "按键",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "按鍵",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "キー割り当て",
                                                                                                                "$else": "Bindings"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "title": {
                                                    "$if $eq($currentlocaletext,ru)": {
                                                        "$then": "Управление",
                                                        "$else": {
                                                            "$if $eq($currentlocaletext,fr)": {
                                                                "$then": "Commandes",
                                                                "$else": {
                                                                    "$if $eq($currentlocaletext,it)": {
                                                                        "$then": "Comandi",
                                                                        "$else": {
                                                                            "$if $eq($currentlocaletext,de)": {
                                                                                "$then": "Steuerung",
                                                                                "$else": {
                                                                                    "$if $eq($currentlocaletext,es)": {
                                                                                        "$then": "Controles",
                                                                                        "$else": {
                                                                                            "$if $eq($currentlocaletext,cn)": {
                                                                                                "$then": "操作",
                                                                                                "$else": {
                                                                                                    "$if $eq($currentlocaletext,tc)": {
                                                                                                        "$then": "操作",
                                                                                                        "$else": {
                                                                                                            "$if $eq($currentlocaletext,jp)": {
                                                                                                                "$then": "操作設定",
                                                                                                                "$else": "Controls"
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                },
                                                "typeicon": "settings"
                                            }
                                        }
                                    ]
                                }
                            },
                            "deselect": {
                                "replace-children": {
                                    "target": "headline_container",
                                    "children": []
                                }
                            }
                        }
                    }
                ]
            }
        ],
        "actions": {
            "activated": {
                "set-value": {
                    "target": "$.@global.CurrentBackgroundImage",
                    "value": "images/backgrounds/menu_bg.jpg"
                }
            }
        }
    }
    if (existing >= 0) tabs.splice(existing, 1, coop)
    else tabs.splice(tabs.findIndex(tab => tab?.id === "category_featured") + 1, 0, coop)
    if (typeof raw === "string") manager.configs.HubPageData = JSON.stringify(hub)
    else if (manager.configs && manager.configs.HubPageData !== hub) manager.configs.HubPageData = hub
}
