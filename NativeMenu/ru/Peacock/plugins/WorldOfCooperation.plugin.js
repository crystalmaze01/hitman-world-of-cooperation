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
            "title": "Кооператив",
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
                            "title": "Создать сеанс",
                            "header": "Пригласить напарника",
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
                                                "header": "Пригласить напарника",
                                                "title": "Создать сеанс",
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
                            "title": "Подключиться",
                            "header": "Код или IP",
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
                                                "header": "Код или IP",
                                                "title": "Подключиться",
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
                            "title": "Мой сеанс",
                            "header": "Команда",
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
                                                "label": "Сеанс и бот",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Пригласить напарника",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Команды группы",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Закрыть сеанс",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Назад",
                                                "type": "cancel"
                                            }
                                        ],
                                        "data": {
                                            "title": "Мой сеанс",
                                            "description": "Проверьте связь или подготовьтесь к старту."
                                        }
                                    },
                                    "onbutton": [
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": "Сведения о сеансе",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Добавить бота",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Убрать бота",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Назад",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Сеанс и бот",
                                                        "description": "Добавьте ECHO в одиночной игре. Команды в чате F5 — /stay, /follow, /mark и /down."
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
                                                            "label": "Копировать локальный IP",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Копировать код сеанса",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Пригласить через Steam",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Назад",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Пригласить напарника",
                                                        "description": "Приглашения доступны хосту."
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
                                                            "label": "Состояние связи",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Проверить готовность",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Обратный отсчёт",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Назад",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Команды группы",
                                                        "description": "Согласуйте действия с напарником."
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
                                                "header": "Команда",
                                                "title": "Мой сеанс",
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
                            "title": "Задание",
                            "header": "Прогресс",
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
                                                "header": "Прогресс",
                                                "title": "Задание",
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
                            "title": "Настройки",
                            "header": "Кооператив",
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
                                                "label": "Совместная игра",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Интерфейс и приватность",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Все настройки",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Назад",
                                                "type": "cancel"
                                            }
                                        ],
                                        "data": {
                                            "title": "Настройки кооператива",
                                            "description": "Изменения действуют на этом компьютере."
                                        }
                                    },
                                    "onbutton": [
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": "Загрузка за хостом",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Ожидание напарника",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Переподключение",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Назад",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Совместная игра",
                                                        "description": "Загрузка задания и связь"
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": "Включить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Выключить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Назад",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Загрузка за хостом",
                                                                    "description": "Попытаться открыть задание хоста. Если меню осталось открытым, выберите задание вручную."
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
                                                                        "label": "Включить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Выключить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Назад",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Ожидание напарника",
                                                                    "description": "Ждать до 90 секунд, пока напарник загружает задание."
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
                                                                        "label": "Включить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Выключить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Назад",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Переподключение",
                                                                    "description": "Восстанавливать связь после разрыва."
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
                                                            "label": "Панель кооператива",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Карта группы",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Режим стримера",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Назад",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Интерфейс и приватность",
                                                        "description": "Выберите, что показывать на экране."
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": "Включить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Выключить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Назад",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Панель кооператива",
                                                                    "description": "Показывать состояние напарника и связи."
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
                                                                        "label": "Включить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Выключить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Назад",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Карта группы",
                                                                    "description": "Показывать карту группы во время задания."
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
                                                                        "label": "Включить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Выключить",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Назад",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Режим стримера",
                                                                    "description": "Скрывать коды и адреса в интерфейсе кооператива."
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
                                                "header": "Кооператив",
                                                "title": "Настройки",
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
                            "title": "Управление",
                            "header": "Клавиши",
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
                                                "header": "Клавиши",
                                                "title": "Управление",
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
