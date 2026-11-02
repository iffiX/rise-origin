import type { HomeContent } from "./types";

const GITHUB_URL = "https://github.com/iffiX/rise-origin";
const RESEARCH_URL = "https://www.beyond-infinity.top/zh/research";

export const HOME_ZH: HomeContent = {
  eyebrow: ["GPU 多物理场引擎", "凌绝系统 · 单设备版"],
  name: "rise-origin",
  identity: [
    "软体、刚体和流体在同一个场景里相互作用，在一块 GPU 上路径追踪。场景运行中可以修改。",
  ],
  links: [
    { text: "文档", href: "/zh-CN/overview" },
    { text: "GitHub", href: GITHUB_URL, isExternal: true },
  ],
  cornerLeft: "Apache-2.0",
  copyright: "© 2026 Muhan Li (iffi / iffiX)",
  pagerLabel: "页面分区",
  pauseLabel: "暂停视频",
  playLabel: "播放视频",
  tiles: [
    { clip: "lab_door" },
    { clip: "home_main" },
    { clip: "pool_crown" },
    { clip: "forest" },
    { clip: "genesis_clouds" },
    { clip: "lab_franka" },
    { clip: "ocean" },
    { clip: "genesis_drop" },
    { clip: "genesis_river" },
    { clip: "lab_hall" },
  ],
  chapters: [
    {
      id: "soft",
      clip: "home_main",
      title: "软体",
      features: [
        "可变形物体，每条连接可设材质",
        "与刚体双向耦合",
        "软体和刚体之间的接触摩擦",
      ],
    },
    {
      id: "rigid",
      clip: "lab_franka",
      title: "刚体",
      features: [
        "铰链、电机和关节限位",
        "不同物体之间的接触",
        "直接导入 URDF 和 MJCF 机器人",
      ],
    },
    {
      id: "fluid",
      clip: "pool_crown",
      title: "流体",
      features: [
        "带自由液面的 FLIP 水",
        "浮力、阻力和波浪",
        "物体和水相互作用",
      ],
    },
    {
      id: "runtime",
      clip: "genesis_river",
      title: "运行中修改",
      features: [
        "运行时添加和移除物体与用户",
        "每次修改作为一个事务提交或回滚",
        "sentinel 移除失稳的物体，运行继续",
      ],
    },
    {
      id: "light",
      clip: "ocean",
      title: "路径追踪",
      features: [
        "自研 GPU 路径追踪器，支持玻璃、金属和折射",
        "下一事件估计和 ReSTIR DI/GI",
        "SVGF 降噪",
      ],
    },
    {
      id: "generated",
      clip: "forest",
      title: "生成内容",
      features: [
        "树、石头和云来自带版本的模块",
        "带侵蚀和断裂的沉积岩",
        "用 Python API 起草和编辑场景",
      ],
    },
  ],
  end: {
    groups: [
      {
        title: "远程、VR 和智能体",
        features: [
          "远程客户端，TLS 加密，AV1 视频",
          "通过 OpenXR 使用 VR",
          "AI 智能体通过 MCP 工具操作",
        ],
      },
    ],
    title: "基于这个引擎的研究",
    papers: [
      {
        venue: "ICLR 2025 Spotlight",
        title: "Freeform endoskeletal robots",
        href: `${RESEARCH_URL}/endoskeletal/`,
      },
      {
        venue: "ICML 2026",
        title: "ECo-MoE",
        href: `${RESEARCH_URL}/eco-moe/`,
      },
      {
        venue: "arXiv 2026",
        title: "Manufacturable blueprints",
        href: `${RESEARCH_URL}/blueprints/`,
      },
    ],
    links: [
      { text: "文档", href: "/zh-CN/overview" },
      { text: "例子", href: "/zh-CN/examples/" },
      { text: "GitHub", href: GITHUB_URL, isExternal: true },
    ],
    note: "现在的几何表示是体素。所有画面都由引擎直接输出。",
  },
};
