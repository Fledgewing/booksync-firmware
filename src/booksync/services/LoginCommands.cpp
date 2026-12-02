// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/services/LoginCommands.h"
namespace booksync {
CommandStatus LoginCommands::command(LoginRequest request, AccountEntry& entry) {
  eraseSecret(&entry, sizeof(entry));
  const auto state = account_.snapshot();
  if (request.ticket.owner != state.ticket.owner || request.ticket.epoch != state.ticket.epoch || !request.id)
    return CommandStatus::Unavailable;
  if (request.action == LoginAction::Retire) {
    if (result_.id == request.id) result_ = {};
    return CommandStatus::Accepted;
  }
  if (request.action == LoginAction::Save || request.action == LoginAction::Replace) return CommandStatus::Unsupported;
  if (request.service != LoginService::Sync && request.service != LoginService::Opds) return CommandStatus::Unsupported;
  if (request.action != LoginAction::SignOut && request.action != LoginAction::Remove)
    return CommandStatus::Unsupported;
  const auto error =
      request.action == LoginAction::SignOut
          ? account_.signOut(request.ticket)
          : account_.removeLogin(request.service == LoginService::Sync ? LoginKind::Sync : LoginKind::Acquisition,
                                 request.ticket);
  const auto after = account_.snapshot();
  result_ = {request.ticket, after.ticket, request.id,
             error == AuthError::None           ? LoginError::None
             : error == AuthError::Unauthorized ? LoginError::Unauthorized
             : error == AuthError::Forbidden    ? LoginError::Forbidden
             : error == AuthError::Stale        ? LoginError::Expired
             : error == AuthError::Unsupported  ? LoginError::Unsupported
             : error == AuthError::Unavailable  ? LoginError::Unavailable
                                                : LoginError::Failed};
  return CommandStatus::Accepted;
}
void LoginCommands::project(AccountView& out) const {
  const auto state = account_.snapshot();
  out.ticket = state.ticket;
  out.signedIn = state.signedIn;
  out.accountSupported = state.capabilities.account;
  out.syncSupported = state.capabilities.sync;
  out.catalogSupported = state.capabilities.acquisition;
  out.syncReady = state.syncAvailable();
  out.catalogReady = state.acquisitionAvailable();
  out.syncOrigin = state.syncOrigin;
  out.catalogOrigin = state.acquisitionOrigin;
  out.syncOutcome = out.catalogOutcome = LoginOutcome::Unknown;
}
}  // namespace booksync
