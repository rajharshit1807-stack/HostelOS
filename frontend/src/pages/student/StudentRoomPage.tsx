import { useCallback, useEffect, useMemo, useState, type FormEvent } from "react";
import { ApiError } from "../../api/client";
import { getMyRoom, listPublicRooms, submitTransferRequest } from "../../api/rooms";
import {
  AlertBanner,
  Badge,
  Button,
  DataTable,
  Input,
  LoadingIndicator,
  Modal,
  Select,
  Textarea,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type { RoomAllocationDto, RoomAvailabilityDto, RoomTransferDto } from "../../types/api";
import { formatDateTimeIST } from "../../utils/format";

function transferBadgeVariant(status: string): "warning" | "success" | "danger" | "neutral" {
  if (status === "Pending") return "warning";
  if (status === "Approved") return "success";
  if (status === "Rejected") return "danger";
  return "neutral";
}

export function StudentRoomPage() {
  const { showToast } = useToast();

  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [hasRoom, setHasRoom] = useState(false);
  const [roomDisplay, setRoomDisplay] = useState("");
  const [currentRoomId, setCurrentRoomId] = useState("");
  const [allocations, setAllocations] = useState<RoomAllocationDto[]>([]);
  const [transfers, setTransfers] = useState<RoomTransferDto[]>([]);
  const [publicRooms, setPublicRooms] = useState<RoomAvailabilityDto[]>([]);

  // Filters
  const [searchQuery, setSearchQuery] = useState("");
  const [blockFilter, setBlockFilter] = useState("");
  const [onlyAvailable, setOnlyAvailable] = useState(true);

  // Transfer Request modal
  const [transferTarget, setTransferTarget] = useState<RoomAvailabilityDto | null>(null);
  const [transferReason, setTransferReason] = useState("");
  const [submittingTransfer, setSubmittingTransfer] = useState(false);

  const loadRoomData = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [myRoom, rooms] = await Promise.all([
        getMyRoom(),
        listPublicRooms({ onlyAvailable: false }),
      ]);
      setHasRoom(myRoom.hasRoom);
      setRoomDisplay(myRoom.roomDisplay);
      setCurrentRoomId(myRoom.roomId);
      setAllocations(myRoom.allocations);
      setTransfers(myRoom.transfers);
      setPublicRooms(rooms);
    } catch (err) {
      setErrorMsg(
        err instanceof ApiError ? err.message : "Unable to load room and transfer information."
      );
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadRoomData();
  }, [loadRoomData]);

  const blockNames = useMemo(() => {
    const names = new Set<string>();
    for (const r of publicRooms) {
      if (r.blockName) names.add(r.blockName);
    }
    return Array.from(names).sort();
  }, [publicRooms]);

  const roomById = useMemo(() => {
    const map = new Map<string, RoomAvailabilityDto>();
    for (const r of publicRooms) map.set(r.roomId, r);
    return map;
  }, [publicRooms]);

  const currentRoomDetails = currentRoomId ? roomById.get(currentRoomId) ?? null : null;

  const hasPendingTransfer = useMemo(
    () => transfers.some((t) => t.status === "Pending"),
    [transfers]
  );

  const filteredRooms = useMemo(() => {
    const q = searchQuery.trim().toLowerCase();
    return publicRooms.filter((r) => {
      if (onlyAvailable && (!r.active || r.availableBeds <= 0)) return false;
      if (blockFilter && r.blockName !== blockFilter) return false;
      if (
        q &&
        !r.roomNumber.toLowerCase().includes(q) &&
        !r.blockName.toLowerCase().includes(q) &&
        !r.roomId.toLowerCase().includes(q)
      ) {
        return false;
      }
      return true;
    });
  }, [publicRooms, onlyAvailable, blockFilter, searchQuery]);

  const formatRoomName = (roomId: string): string => {
    const r = roomById.get(roomId);
    if (!r) return roomId || "—";
    return `${r.blockName} — Room ${r.roomNumber}`;
  };

  const handleSubmitTransfer = async (e: FormEvent) => {
    e.preventDefault();
    if (!transferTarget) return;
    if (!transferReason.trim()) {
      showToast("Please explain why you are requesting a room transfer.", "error");
      return;
    }
    setSubmittingTransfer(true);
    try {
      const res = await submitTransferRequest({
        toRoomId: transferTarget.roomId,
        reason: transferReason.trim(),
      });
      showToast(res.message, "success");
      setTransferTarget(null);
      setTransferReason("");
      await loadRoomData();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Transfer request failed.", "error");
    } finally {
      setSubmittingTransfer(false);
    }
  };

  const roomColumns: TableColumn<RoomAvailabilityDto>[] = [
    {
      key: "room",
      header: "Room",
      render: (r) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">
            {r.blockName} — Room {r.roomNumber}
          </p>
          <p className="text-xs text-[var(--text-secondary)]">{r.roomId}</p>
        </div>
      ),
    },
    {
      key: "capacity",
      header: "Beds",
      render: (r) => (
        <span className="text-sm text-[var(--text-primary)]">
          {r.occupiedCount} occupied / {r.capacity} total
        </span>
      ),
    },
    {
      key: "available",
      header: "Availability",
      render: (r) => (
        <Badge variant={r.active && r.availableBeds > 0 ? "success" : "neutral"}>
          {r.active
            ? r.availableBeds > 0
              ? `${r.availableBeds} bed${r.availableBeds === 1 ? "" : "s"} free`
              : "Full"
            : "Inactive"}
        </Badge>
      ),
    },
    {
      key: "action",
      header: "Transfer",
      className: "text-right",
      render: (r) => {
        if (!hasRoom) {
          return <span className="text-xs text-[var(--text-secondary)]">Allocation required</span>;
        }
        if (r.roomId === currentRoomId) {
          return <Badge variant="info">Current room</Badge>;
        }
        if (hasPendingTransfer) {
          return <span className="text-xs text-[var(--text-secondary)]">Request pending</span>;
        }
        return (
          <Button
            size="sm"
            variant="secondary"
            disabled={!r.active || r.availableBeds <= 0}
            onClick={() => {
              setTransferTarget(r);
              setTransferReason("");
            }}
          >
            Request Transfer
          </Button>
        );
      },
    },
  ];

  const transferColumns: TableColumn<RoomTransferDto>[] = [
    {
      key: "id",
      header: "Request",
      render: (t) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{t.transferId}</p>
          <p className="text-xs text-[var(--text-secondary)]">{formatDateTimeIST(t.createdAt)}</p>
        </div>
      ),
    },
    {
      key: "move",
      header: "Move",
      render: (t) => (
        <div className="text-xs">
          <p className="text-[var(--text-secondary)]">From: {formatRoomName(t.fromRoomId)}</p>
          <p className="font-medium text-[var(--text-primary)]">To: {formatRoomName(t.toRoomId)}</p>
        </div>
      ),
    },
    {
      key: "reason",
      header: "Reason",
      render: (t) => <span className="text-sm text-[var(--text-primary)]">{t.reason}</span>,
    },
    {
      key: "status",
      header: "Status",
      render: (t) => (
        <div>
          <Badge variant={transferBadgeVariant(t.status)}>{t.status}</Badge>
          {t.decisionNote && (
            <p className="mt-1 text-xs text-[var(--text-secondary)]">Note: {t.decisionNote}</p>
          )}
        </div>
      ),
    },
  ];

  const allocationColumns: TableColumn<RoomAllocationDto>[] = [
    {
      key: "room",
      header: "Room",
      render: (a) => <span className="font-medium">{formatRoomName(a.roomId)}</span>,
    },
    {
      key: "start",
      header: "Assigned On",
      render: (a) => (
        <span className="text-xs text-[var(--text-secondary)]">{formatDateTimeIST(a.startAt)}</span>
      ),
    },
    {
      key: "end",
      header: "Ended On",
      render: (a) => (
        <span className="text-xs text-[var(--text-secondary)]">
          {a.endAt > 0 ? formatDateTimeIST(a.endAt) : "Current"}
        </span>
      ),
    },
    {
      key: "status",
      header: "Status",
      render: (a) => (
        <Badge variant={a.active ? "success" : "neutral"}>{a.active ? "Active" : "Past"}</Badge>
      ),
    },
  ];

  if (loading) {
    return <LoadingIndicator label="Loading room details..." />;
  }

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">My Room & Transfers</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            View your allocated room, browse available hostel rooms, and track transfer requests.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadRoomData()}>
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading room info" message={errorMsg} />}

      {/* Current Room Summary */}
      <section className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5">
        <h3 className="text-sm font-semibold text-[var(--text-heading)]">Current Allocation</h3>
        {hasRoom ? (
          <dl className="mt-3 grid grid-cols-1 gap-3 sm:grid-cols-3 text-sm">
            <div className="rounded-lg bg-[var(--bg-surface-muted)] px-3.5 py-2.5">
              <dt className="text-xs text-[var(--text-secondary)]">Room</dt>
              <dd className="mt-0.5 font-semibold text-[var(--text-heading)]">{roomDisplay}</dd>
            </div>
            <div className="rounded-lg bg-[var(--bg-surface-muted)] px-3.5 py-2.5">
              <dt className="text-xs text-[var(--text-secondary)]">Block</dt>
              <dd className="mt-0.5 font-medium text-[var(--text-primary)]">
                {currentRoomDetails?.blockName ?? "—"}
              </dd>
            </div>
            <div className="rounded-lg bg-[var(--bg-surface-muted)] px-3.5 py-2.5">
              <dt className="text-xs text-[var(--text-secondary)]">Room Capacity</dt>
              <dd className="mt-0.5 font-medium text-[var(--text-primary)]">
                {currentRoomDetails
                  ? `${currentRoomDetails.occupiedCount} of ${currentRoomDetails.capacity} beds occupied`
                  : "Active"}
              </dd>
            </div>
          </dl>
        ) : (
          <div className="mt-3">
            <AlertBanner
              variant="info"
              title="No room allocated yet"
              message="A Warden needs to assign you a hostel room before you can submit transfer requests or file room complaints."
            />
          </div>
        )}
      </section>

      {/* Available Rooms Directory */}
      <section className="space-y-4">
        <div>
          <h3 className="text-base font-semibold text-[var(--text-heading)]">Hostel Rooms</h3>
          <p className="text-xs text-[var(--text-secondary)]">
            Showing room capacities and open beds without exposing resident personal information.
          </p>
        </div>

        <div className="grid grid-cols-1 gap-3 sm:grid-cols-3">
          <Input
            label="Search rooms"
            placeholder="Room number or block..."
            value={searchQuery}
            onChange={(e) => setSearchQuery(e.target.value)}
          />
          <Select
            label="Block"
            value={blockFilter}
            onChange={(e) => setBlockFilter(e.target.value)}
            options={[
              { value: "", label: "All blocks" },
              ...blockNames.map((b) => ({ value: b, label: b })),
            ]}
          />
          <div className="flex items-end pb-2">
            <label className="inline-flex items-center gap-2 text-sm text-[var(--text-primary)] cursor-pointer">
              <input
                type="checkbox"
                checked={onlyAvailable}
                onChange={(e) => setOnlyAvailable(e.target.checked)}
                className="h-4 w-4 accent-[var(--brand-primary)]"
              />
              <span>Only available rooms</span>
            </label>
          </div>
        </div>

        <DataTable
          columns={roomColumns}
          data={filteredRooms}
          rowKey={(r) => r.roomId}
          emptyTitle="No matching rooms"
          emptyDescription="Try clearing filters or unchecking 'Only available rooms'."
        />
      </section>

      {/* Transfer Requests History */}
      <section className="space-y-3">
        <h3 className="text-base font-semibold text-[var(--text-heading)]">
          My Transfer Requests
        </h3>
        <DataTable
          columns={transferColumns}
          data={transfers}
          rowKey={(t) => t.transferId}
          emptyTitle="No transfer requests submitted"
          emptyDescription="If you need to move to another available room, select one above and submit a transfer request."
        />
      </section>

      {/* Allocation History */}
      {allocations.length > 0 && (
        <section className="space-y-3">
          <h3 className="text-base font-semibold text-[var(--text-heading)]">
            Allocation History
          </h3>
          <DataTable
            columns={allocationColumns}
            data={allocations}
            rowKey={(a) => a.allocationId}
          />
        </section>
      )}

      {/* Submit Transfer Modal */}
      <Modal
        open={transferTarget !== null}
        title="Request Room Transfer"
        onClose={() => !submittingTransfer && setTransferTarget(null)}
      >
        {transferTarget && (
          <form onSubmit={(e) => void handleSubmitTransfer(e)} className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-sm">
              <p className="font-medium text-[var(--text-heading)]">
                Target: {transferTarget.blockName} — Room {transferTarget.roomNumber}
              </p>
              <p className="text-xs text-[var(--text-secondary)]">
                From: {roomDisplay} • {transferTarget.availableBeds} bed(s) available
              </p>
            </div>
            <Textarea
              label="Reason for Transfer"
              required
              value={transferReason}
              onChange={(e) => setTransferReason(e.target.value)}
              placeholder="Explain why you want to move to this room"
            />
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={submittingTransfer}
                onClick={() => setTransferTarget(null)}
              >
                Cancel
              </Button>
              <Button type="submit" loading={submittingTransfer}>
                Submit Request
              </Button>
            </div>
          </form>
        )}
      </Modal>
    </div>
  );
}
