# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The editor package: the working context and its session organs.

The Editor is the door: it owns the locked session folder, the journal,
the scene index, the material table, and a handle on the shared
realization cache; drafts and module bodies see only its access wall. The
organs are pure and testable on their own, and the folder manager names
every location the layer puts on disk.
"""

from .folder_manager import FolderManager
from .index import (
    SceneIndex,
    SceneIndexBlock,
    SceneIndexCellHit,
    SceneIndexOverlapHit,
)
from .journal import EditorJournal, EditorJournalEntry
from .cache import (
    RealizationCache,
    RealizationCacheHit,
    RealizationCacheStatus,
)
from .material import (
    EditorMaterialDataTable,
    EditorMaterialRequireTable,
)
from .editor import Editor, EditorAccess

__all__ = [
    "FolderManager",
    "SceneIndex",
    "SceneIndexBlock",
    "SceneIndexCellHit",
    "SceneIndexOverlapHit",
    "EditorJournal",
    "EditorJournalEntry",
    "RealizationCache",
    "RealizationCacheHit",
    "RealizationCacheStatus",
    "EditorMaterialDataTable",
    "EditorMaterialRequireTable",
    "Editor",
    "EditorAccess",
]
