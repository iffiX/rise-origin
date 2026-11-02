import type { HomeContent } from "./types";

const GITHUB_URL = "https://github.com/iffiX/rise-origin";
const RESEARCH_URL = "https://www.beyond-infinity.top/research";

export const HOME_EN: HomeContent = {
  eyebrow: ["GPU multiphysics engine", "RISE · single-device edition"],
  name: "rise-origin",
  identity: [
    "Soft bodies, rigid bodies and fluids act on each other in one scene, path-traced on one GPU. You can change the scene while it runs.",
  ],
  links: [
    { text: "Docs", href: "/overview" },
    { text: "GitHub", href: GITHUB_URL, isExternal: true },
  ],
  cornerLeft: "Apache-2.0",
  copyright: "© 2026 Muhan Li (iffi / iffiX)",
  pagerLabel: "Sections of this page",
  pauseLabel: "Pause the videos",
  playLabel: "Play the videos",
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
      title: "Soft",
      features: [
        "Deformable bodies with per-link materials",
        "Two-way coupling with rigid bodies",
        "Friction between soft and rigid contact",
      ],
    },
    {
      id: "rigid",
      clip: "lab_franka",
      title: "Rigid",
      features: [
        "Hinges, motors and joint limits",
        "Contact between separate bodies",
        "URDF and MJCF robots import directly",
      ],
    },
    {
      id: "fluid",
      clip: "pool_crown",
      title: "Fluid",
      features: [
        "FLIP water with a free surface",
        "Buoyancy, drag and waves",
        "Bodies and water act on each other",
      ],
    },
    {
      id: "runtime",
      clip: "genesis_river",
      title: "Changes while it runs",
      features: [
        "Insert and remove bodies and users at runtime",
        "Each change commits or rolls back as one transaction",
        "A sentinel removes an unstable body, and the run continues",
      ],
    },
    {
      id: "light",
      clip: "ocean",
      title: "Path-traced light",
      features: [
        "Own GPU path tracer with glass, metal and refraction",
        "Next event estimation and ReSTIR DI/GI",
        "SVGF denoiser",
      ],
    },
    {
      id: "generated",
      clip: "forest",
      title: "Generated matter",
      features: [
        "Trees, rocks and clouds from versioned modules",
        "Sediment rock with erosion and fracture",
        "Python API for drafting and editing scenes",
      ],
    },
  ],
  end: {
    groups: [
      {
        title: "Remote, VR and agents",
        features: [
          "Remote clients over TLS with AV1 video",
          "VR through OpenXR",
          "AI agents through MCP tools",
        ],
      },
    ],
    title: "Research on this engine",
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
      { text: "Docs", href: "/overview" },
      { text: "Examples", href: "/examples/" },
      { text: "GitHub", href: GITHUB_URL, isExternal: true },
    ],
    note: "Geometry is voxels today. All footage is the engine's own output.",
  },
};
