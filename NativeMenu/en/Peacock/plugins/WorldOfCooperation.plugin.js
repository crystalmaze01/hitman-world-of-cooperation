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
            "title": "Co-op",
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
                            "title": "Create session",
                            "header": "Invite a partner",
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
                                                "header": "Invite a partner",
                                                "title": "Create session",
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
                            "title": "Join session",
                            "header": "Code or IP",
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
                                                "header": "Code or IP",
                                                "title": "Join session",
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
                            "title": "My session",
                            "header": "Team",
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
                                                "label": "Session and bot",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Invite partner",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Team actions",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "End session",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Back",
                                                "type": "cancel"
                                            }
                                        ],
                                        "data": {
                                            "title": "My session",
                                            "description": "Check the connection or get ready together."
                                        }
                                    },
                                    "onbutton": [
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": "Session details",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Add test bot",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Remove test bot",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Back",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Session and bot",
                                                        "description": "Start ECHO in solo play. Use F5 for /stay, /follow, /mark and /down."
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
                                                            "label": "Copy LAN address",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Copy relay code",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Invite via Steam",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Back",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Invite partner",
                                                        "description": "Only the host can send an invitation."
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
                                                            "label": "Connection status",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Ready check",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Countdown",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Back",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Team actions",
                                                        "description": "Coordinate with your partner."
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
                                                "header": "Team",
                                                "title": "My session",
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
                            "title": "Mission",
                            "header": "Progress",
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
                                                "header": "Progress",
                                                "title": "Mission",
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
                            "title": "Settings",
                            "header": "Co-op",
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
                                                "label": "Playing together",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "HUD and privacy",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "All settings",
                                                "icon": "arrowright"
                                            },
                                            {
                                                "label": "Back",
                                                "type": "cancel"
                                            }
                                        ],
                                        "data": {
                                            "title": "Co-op settings",
                                            "description": "Changes apply on this PC."
                                        }
                                    },
                                    "onbutton": [
                                        {
                                            "show-modal": {
                                                "config": {
                                                    "view": "menu3.modal.ModalDialogGeneric",
                                                    "buttons": [
                                                        {
                                                            "label": "Follow the host",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Wait for partner",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Auto reconnect",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Back",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "Playing together",
                                                        "description": "Mission start and connection"
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": "On",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Off",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Back",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Follow the host",
                                                                    "description": "Try to open the mission the host starts. If the menu stays open, select it manually."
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
                                                                        "label": "On",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Off",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Back",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Wait for partner",
                                                                    "description": "Wait up to 90 seconds for your partner to load the mission."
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
                                                                        "label": "On",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Off",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Back",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Auto reconnect",
                                                                    "description": "Try to rejoin after a connection loss."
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
                                                            "label": "Co-op HUD",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Team map",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Streamer mode",
                                                            "icon": "arrowright"
                                                        },
                                                        {
                                                            "label": "Back",
                                                            "type": "cancel"
                                                        }
                                                    ],
                                                    "data": {
                                                        "title": "HUD and privacy",
                                                        "description": "Choose what appears on screen."
                                                    }
                                                },
                                                "onbutton": [
                                                    {
                                                        "show-modal": {
                                                            "config": {
                                                                "view": "menu3.modal.ModalDialogGeneric",
                                                                "buttons": [
                                                                    {
                                                                        "label": "On",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Off",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Back",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Co-op HUD",
                                                                    "description": "Show partner and connection status."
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
                                                                        "label": "On",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Off",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Back",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Team map",
                                                                    "description": "Show the team map during a mission."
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
                                                                        "label": "On",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Off",
                                                                        "icon": "arrowright"
                                                                    },
                                                                    {
                                                                        "label": "Back",
                                                                        "type": "cancel"
                                                                    }
                                                                ],
                                                                "data": {
                                                                    "title": "Streamer mode",
                                                                    "description": "Mask session codes and addresses in the co-op interface."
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
                                                "header": "Co-op",
                                                "title": "Settings",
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
                            "title": "Controls",
                            "header": "Bindings",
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
                                                "header": "Bindings",
                                                "title": "Controls",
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
