export interface WallTile {
  clip: string;
}

/** What the engine supports under one heading. */
export interface FeatureGroup {
  title: string;
  features: readonly string[];
}

/** One screen: a render on the right, and a feature group on the left. */
export interface Chapter extends FeatureGroup {
  id: string;
  clip: string;
}

export interface HomeLink {
  text: string;
  href: string;
  isExternal?: boolean;
}

export interface Paper {
  venue: string;
  title: string;
  href: string;
}

export interface HomeContent {
  eyebrow: readonly string[];
  name: string;
  identity: readonly string[];
  links: readonly HomeLink[];
  cornerLeft: string;
  copyright: string;
  tiles: readonly WallTile[];
  chapters: readonly Chapter[];
  end: {
    groups: readonly FeatureGroup[];
    title: string;
    papers: readonly Paper[];
    links: readonly HomeLink[];
    note: string;
  };
  pagerLabel: string;
  pauseLabel: string;
  playLabel: string;
}
