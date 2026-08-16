# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Account simulation sub-configuration.

Every field defaults to ``None`` and is only written when supplied, so an
omitted argument keeps the engine's built-in default.
"""

from typing import List, Optional, Union

from rise_origin import (
    RSC_SimulationUser,
    RSC_SimulationUserAuthenticationConstant,
    RSC_SimulationUserAuthenticationConstantAccount,
    RSE_SimulationUserType,
)
from rise_origin.rsc._utils import _apply

__all__ = [
    "UserAuthenticationConstantAccount",
    "UserAuthenticationConstant",
    "User",
]


class UserAuthenticationConstantAccount(RSC_SimulationUserAuthenticationConstantAccount):
    """One account the world admits.

    Args:
        name: Name the client connects under, also the prefix of everything it makes.
        password: Token checked at connect, held as written.
        type: What the account may reach.
    """

    def __init__(
        self,
        name: Optional[str] = None,
        password: Optional[str] = None,
        type: Optional[RSE_SimulationUserType] = None,
    ) -> None:
        super().__init__()
        _apply(self, name=name, password=password, type=type)


class UserAuthenticationConstant(RSC_SimulationUserAuthenticationConstant):
    """Accounts written into the world, checked as they stand.

    Args:
        accounts: Accounts the world admits. Empty admits nobody.
    """

    def __init__(
        self, *, accounts: Optional[List[UserAuthenticationConstantAccount]] = None
    ) -> None:
        super().__init__()
        _apply(self, accounts=accounts)


#: A source of the accounts the world admits.
AuthenticationSpec = Union[UserAuthenticationConstant]


class User(RSC_SimulationUser):
    """Who may reach the world, and what each of them may reach.

    Args:
        authentication: Accounts the world admits, checked once a channel is up.
    """

    def __init__(self, *, authentication: Optional[AuthenticationSpec] = None) -> None:
        super().__init__()
        _apply(self, authentication=authentication)
