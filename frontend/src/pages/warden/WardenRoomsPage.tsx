import { useCallback, useEffect, useMemo, useState, type FormEvent } from "react";
import { Building2, Plus } from "lucide-react";
import { Link } from "react-router-dom";
import { ApiError } from "../../api/client";
import {
  allocateStudentToRoom,
  createBlock,
  createRoom,
  decideTransferRequest,
  getAllocationAuditHistory,
  linkBlockToNode,
  listBlocks,
  listCampusNodes,
  listTransfers,
  listWardenRooms,
  setBlockActive,
  updateRoomSingleField,
  vacateStudentRoom,
} from "../../api/rooms";
import { listStudents, listUsers } from "../../api/users";
import {
  AlertBanner,
  Badge,
  Button,
  ConfirmationDialog,
  DataTable,
  Input,
  Modal,
  Select,
  Textarea,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type {
  CampusNodeDto,
  HostelBlockDto,
  PublicUserView,
  RoomAllocationDto,
  RoomTransferDto,
  RoomWardenDto,
  StudentProfile,
} from "../../types/api";
import { formatDateTimeIST } from "../../utils/format";

type TabKey = "rooms" | "blocks" | "transfers" | "history";

const ROOM_CAPACITY_OPTIONS = [
  { value: "1", label: "1 bed — Single Occupancy" },
  { value: "2", label: "2 beds — Double Sharing" },
  { value: "3", label: "3 beds — Triple Sharing" },
  { value: "4", label: "4 beds — Four Sharing" },
  { value: "5", label: "5 beds — Five Sharing" },
  { value: "6", label: "6 beds — Six Sharing" },
];

function formatCapacityLabel(capacity: number): string {
  const found = ROOM_CAPACITY_OPTIONS.find((opt) => Number(opt.value) === capacity);
  return found ? found.label : `${capacity} beds`;
}

function transferBadgeVariant(status: string): "warning" | "success" | "danger" | "neutral" {
  if (status === "Pending") return "warning";
  if (status === "Approved") return "success";
  if (status === "Rejected") return "danger";
  return "neutral";
}

export function WardenRoomsPage() {
  const { showToast } = useToast();

  const [activeTab, setActiveTab] = useState<TabKey>("rooms");
  const [blocks, setBlocks] = useState<HostelBlockDto[]>([]);
  const [campusNodes, setCampusNodes] = useState<CampusNodeDto[]>([]);
  const [rooms, setRooms] = useState<RoomWardenDto[]>([]);
  const [transfers, setTransfers] = useState<RoomTransferDto[]>([]);
  const [allocations, setAllocations] = useState<RoomAllocationDto[]>([]);
  const [students, setStudents] = useState<StudentProfile[]>([]);
  const [users, setUsers] = useState<PublicUserView[]>([]);
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  // Filters
  const [blockFilter, setBlockFilter] = useState("");
  const [roomSearch, setRoomSearch] = useState("");
  const [onlyAvailable, setOnlyAvailable] = useState(false);
  const [transferFilter, setTransferFilter] = useState<"pending" | "all">("pending");

  // Create Block modal
  const [createBlockOpen, setCreateBlockOpen] = useState(false);
  const [newBlockName, setNewBlockName] = useState("");
  const [creatingBlock, setCreatingBlock] = useState(false);

  // Link Block Node modal
  const [linkBlockTarget, setLinkBlockTarget] = useState<HostelBlockDto | null>(null);
  const [selectedNodeId, setSelectedNodeId] = useState("");
  const [linkingNode, setLinkingNode] = useState(false);

  // Block Active confirmation
  const [blockToggleTarget, setBlockToggleTarget] = useState<{
    block: HostelBlockDto;
    nextActive: boolean;
  } | null>(null);
  const [togglingBlock, setTogglingBlock] = useState(false);

  // Create Room modal
  const [createRoomOpen, setCreateRoomOpen] = useState(false);
  const [roomBlockId, setRoomBlockId] = useState("");
  const [roomNumberInput, setRoomNumberInput] = useState("");
  const [roomCapacityInput, setRoomCapacityInput] = useState("2");
  const [creatingRoom, setCreatingRoom] = useState(false);

  // Edit Room modal (strictly separate single-field updates)
  const [editRoomTarget, setEditRoomTarget] = useState<RoomWardenDto | null>(null);
  const [editCapacity, setEditCapacity] = useState("");
  const [editRoomNumber, setEditRoomNumber] = useState("");
  const [savingRoomField, setSavingRoomField] = useState<"capacity" | "roomNumber" | "active" | null>(
    null
  );

  // Allocate Student modal
  const [allocateTargetRoom, setAllocateTargetRoom] = useState<RoomWardenDto | null>(null);
  const [allocateStudentId, setAllocateStudentId] = useState("");
  const [allocating, setAllocating] = useState(false);

  // Vacate Student confirmation
  const [vacateTarget, setVacateTarget] = useState<{
    studentId: string;
    studentLabel: string;
    roomLabel: string;
  } | null>(null);
  const [vacating, setVacating] = useState(false);

  // Transfer Decision modal
  const [transferDecisionTarget, setTransferDecisionTarget] = useState<{
    transfer: RoomTransferDto;
    approve: boolean;
  } | null>(null);
  const [decisionNote, setDecisionNote] = useState("");
  const [decidingTransfer, setDecidingTransfer] = useState(false);

  const loadAll = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [
        allBlocks,
        allRooms,
        allTransfers,
        auditHistory,
        allStudents,
        allUsers,
        campusData,
      ] = await Promise.all([
        listBlocks(),
        listWardenRooms(),
        listTransfers(transferFilter),
        getAllocationAuditHistory(),
        listStudents("all"),
        listUsers(),
        listCampusNodes(),
      ]);
      setBlocks(allBlocks);
      setRooms(allRooms);
      setTransfers(allTransfers);
      setAllocations(auditHistory.allocations);
      setStudents(allStudents);
      setUsers(allUsers);
      setCampusNodes(campusData.nodes);
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Failed to load room management data.";
      setErrorMsg(msg);
    } finally {
      setLoading(false);
    }
  }, [transferFilter]);

  useEffect(() => {
    void loadAll();
  }, [loadAll]);

  const blockMap = useMemo(() => {
    const map = new Map<string, HostelBlockDto>();
    for (const b of blocks) map.set(b.blockId, b);
    return map;
  }, [blocks]);

  const roomMap = useMemo(() => {
    const map = new Map<string, RoomWardenDto>();
    for (const r of rooms) map.set(r.roomId, r);
    return map;
  }, [rooms]);

  const nodeMap = useMemo(() => {
    const map = new Map<string, CampusNodeDto>();
    for (const n of campusNodes) map.set(n.nodeId, n);
    return map;
  }, [campusNodes]);

  const studentLabelMap = useMemo(() => {
    const userById = new Map<string, PublicUserView>();
    for (const u of users) userById.set(u.userId, u);
    const map = new Map<string, { label: string; user: PublicUserView | null }>();
    for (const s of students) {
      const u = userById.get(s.userId) ?? null;
      map.set(s.studentId, {
        label: u ? `${u.name} (${s.studentId} • ${s.rollNumber})` : s.studentId,
        user: u,
      });
    }
    return map;
  }, [students, users]);

  const allocatedStudentIds = useMemo(() => {
    const set = new Set<string>();
    for (const r of rooms) {
      for (const sid of r.occupantIds) set.add(sid);
    }
    return set;
  }, [rooms]);

  const eligibleUnallocatedStudents = useMemo(() => {
    const userById = new Map<string, PublicUserView>();
    for (const u of users) userById.set(u.userId, u);
    return students.filter((s) => {
      if (allocatedStudentIds.has(s.studentId)) return false;
      const u = userById.get(s.userId);
      return Boolean(u && u.active && u.approvalStatus === "Approved");
    });
  }, [students, users, allocatedStudentIds]);

  const filteredRooms = useMemo(() => {
    const q = roomSearch.trim().toLowerCase();
    return rooms.filter((r) => {
      if (onlyAvailable && (!r.active || r.availableBeds <= 0)) return false;
      const blkName = blockMap.get(r.blockId)?.name ?? "";
      if (blockFilter && r.blockId !== blockFilter) return false;
      if (q && !r.roomNumber.toLowerCase().includes(q) && !r.roomId.toLowerCase().includes(q) && !blkName.toLowerCase().includes(q)) {
        return false;
      }
      return true;
    });
  }, [rooms, onlyAvailable, blockFilter, roomSearch, blockMap]);

  const formatRoomDisplay = (roomId: string): string => {
    const r = roomMap.get(roomId);
    if (!r) return roomId || "—";
    const bName = blockMap.get(r.blockId)?.name ?? r.blockId;
    return `${bName} — ${r.roomNumber} (${r.roomId})`;
  };

  // --- Block Handlers ---
  const handleCreateBlock = async (e: FormEvent) => {
    e.preventDefault();
    if (!newBlockName.trim()) {
      showToast("Block name is required.", "error");
      return;
    }
    setCreatingBlock(true);
    try {
      const res = await createBlock(newBlockName.trim());
      showToast(`Block ${res.blockId} created.`, "success");
      setCreateBlockOpen(false);
      setNewBlockName("");
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to create block.", "error");
    } finally {
      setCreatingBlock(false);
    }
  };

  const handleLinkNode = async (e: FormEvent) => {
    e.preventDefault();
    if (!linkBlockTarget) return;
    setLinkingNode(true);
    try {
      const res = await linkBlockToNode(linkBlockTarget.blockId, selectedNodeId);
      showToast(res.message, "success");
      setLinkBlockTarget(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to link campus node.", "error");
    } finally {
      setLinkingNode(false);
    }
  };

  const handleToggleBlockActive = async () => {
    if (!blockToggleTarget) return;
    setTogglingBlock(true);
    try {
      const res = await setBlockActive(
        blockToggleTarget.block.blockId,
        blockToggleTarget.nextActive
      );
      showToast(res.message, "success");
      setBlockToggleTarget(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to update block status.", "error");
    } finally {
      setTogglingBlock(false);
    }
  };

  // --- Room Handlers ---
  const openCreateRoom = () => {
    const firstActive = blocks.find((b) => b.active);
    setRoomBlockId(firstActive?.blockId ?? blocks[0]?.blockId ?? "");
    setRoomNumberInput("");
    setRoomCapacityInput("2");
    setCreateRoomOpen(true);
  };

  const handleCreateRoom = async (e: FormEvent) => {
    e.preventDefault();
    const cap = Number.parseInt(roomCapacityInput, 10);
    if (!roomBlockId || !roomNumberInput.trim() || !Number.isInteger(cap) || cap < 1 || cap > 6) {
      showToast("Select a block, room number, and a supported room capacity (1 to 6 beds).", "error");
      return;
    }
    setCreatingRoom(true);
    try {
      const res = await createRoom({
        blockId: roomBlockId,
        roomNumber: roomNumberInput.trim(),
        capacity: cap,
      });
      showToast(`Room ${res.roomId} created.`, "success");
      setCreateRoomOpen(false);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to create room.", "error");
    } finally {
      setCreatingRoom(false);
    }
  };

  const openEditRoom = (room: RoomWardenDto) => {
    setEditRoomTarget(room);
    const clampedInitial = Math.min(6, Math.max(1, room.capacity));
    setEditCapacity(String(clampedInitial));
    setEditRoomNumber(room.roomNumber);
  };

  const handleSingleRoomUpdate = async (
    field: "capacity" | "roomNumber" | "active",
    nextActive?: boolean
  ) => {
    if (!editRoomTarget) return;
    if (field === "capacity") {
      const cap = Number.parseInt(editCapacity, 10);
      if (!Number.isInteger(cap) || cap < 1 || cap > 6) {
        showToast("Room capacity must be between 1 and 6 beds.", "error");
        return;
      }
      if (cap < editRoomTarget.occupiedCount) {
        showToast(
          `Cannot reduce capacity below current occupancy (${editRoomTarget.occupiedCount} occupied).`,
          "error"
        );
        return;
      }
    }
    if (field === "roomNumber" && !editRoomNumber.trim()) {
      showToast("Room number cannot be empty.", "error");
      return;
    }

    setSavingRoomField(field);
    try {
      if (field === "capacity") {
        const cap = Number.parseInt(editCapacity, 10);
        await updateRoomSingleField(editRoomTarget.roomId, { capacity: cap });
        showToast(`Room ${editRoomTarget.roomId} capacity updated to ${formatCapacityLabel(cap)}.`, "success");
      } else if (field === "roomNumber") {
        await updateRoomSingleField(editRoomTarget.roomId, {
          roomNumber: editRoomNumber.trim(),
        });
        showToast(`Room ${editRoomTarget.roomId} renamed to ${editRoomNumber.trim()}.`, "success");
      } else if (field === "active") {
        await updateRoomSingleField(editRoomTarget.roomId, { active: Boolean(nextActive) });
        showToast(
          `Room ${editRoomTarget.roomId} ${nextActive ? "activated" : "deactivated"}.`,
          "success"
        );
      }
      setEditRoomTarget(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to update room.", "error");
    } finally {
      setSavingRoomField(null);
    }
  };

  // --- Allocation Handlers ---
  const openAllocateModal = (room: RoomWardenDto) => {
    setAllocateTargetRoom(room);
    setAllocateStudentId(eligibleUnallocatedStudents[0]?.studentId ?? "");
  };

  const handleAllocateStudent = async (e: FormEvent) => {
    e.preventDefault();
    if (!allocateTargetRoom || !allocateStudentId) return;
    setAllocating(true);
    try {
      const res = await allocateStudentToRoom({
        studentId: allocateStudentId,
        roomId: allocateTargetRoom.roomId,
      });
      showToast(res.message, "success");
      setAllocateTargetRoom(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Allocation failed.", "error");
    } finally {
      setAllocating(false);
    }
  };

  const handleConfirmVacate = async () => {
    if (!vacateTarget) return;
    setVacating(true);
    try {
      const res = await vacateStudentRoom(vacateTarget.studentId);
      showToast(res.message, "success");
      setVacateTarget(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to vacate room.", "error");
    } finally {
      setVacating(false);
    }
  };

  // --- Transfer Handlers ---
  const openTransferDecision = (transfer: RoomTransferDto, approve: boolean) => {
    setTransferDecisionTarget({ transfer, approve });
    setDecisionNote("");
  };

  const handleDecideTransfer = async (e: FormEvent) => {
    e.preventDefault();
    if (!transferDecisionTarget) return;
    if (!transferDecisionTarget.approve && !decisionNote.trim()) {
      showToast("A non-empty decision note is required when rejecting a transfer.", "error");
      return;
    }
    setDecidingTransfer(true);
    try {
      const res = await decideTransferRequest(transferDecisionTarget.transfer.transferId, {
        approve: transferDecisionTarget.approve,
        note: decisionNote.trim() || undefined,
      });
      showToast(res.message, transferDecisionTarget.approve ? "success" : "info");
      setTransferDecisionTarget(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to process transfer.", "error");
    } finally {
      setDecidingTransfer(false);
    }
  };

  // --- Table Columns ---
  const roomColumns: TableColumn<RoomWardenDto>[] = [
    {
      key: "room",
      header: "Room",
      render: (r) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">
            {blockMap.get(r.blockId)?.name ?? r.blockId} — {r.roomNumber}
          </p>
          <p className="text-xs text-[var(--text-secondary)]">{r.roomId}</p>
        </div>
      ),
    },
    {
      key: "occupancy",
      header: "Occupancy",
      render: (r) => (
        <div>
          <p className="font-medium text-[var(--text-primary)]">
            {r.occupiedCount} / {r.capacity} beds
          </p>
          <p className="text-xs text-[var(--text-secondary)]">
            {r.availableBeds} available
          </p>
        </div>
      ),
    },
    {
      key: "occupants",
      header: "Current Occupants",
      render: (r) =>
        r.occupantIds.length === 0 ? (
          <span className="text-xs text-[var(--text-secondary)]">Empty</span>
        ) : (
          <div className="flex flex-wrap gap-1.5">
            {r.occupantIds.map((sid) => {
              const info = studentLabelMap.get(sid);
              return (
                <span
                  key={sid}
                  className="inline-flex items-center gap-1.5 rounded border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-2 py-0.5 text-xs"
                >
                  <span>{info?.label ?? sid}</span>
                  <button
                    type="button"
                    onClick={() =>
                      setVacateTarget({
                        studentId: sid,
                        studentLabel: info?.label ?? sid,
                        roomLabel: `${r.roomNumber} (${r.roomId})`,
                      })
                    }
                    className="font-medium text-[var(--status-danger)] hover:underline cursor-pointer"
                  >
                    Vacate
                  </button>
                </span>
              );
            })}
          </div>
        ),
    },
    {
      key: "status",
      header: "Status",
      render: (r) => (
        <Badge variant={r.active ? "success" : "neutral"}>
          {r.active ? "Active" : "Inactive"}
        </Badge>
      ),
    },
    {
      key: "actions",
      header: "Actions",
      className: "text-right",
      render: (r) => (
        <div className="flex justify-end gap-2">
          <Button
            size="sm"
            disabled={!r.active || r.availableBeds <= 0}
            onClick={() => openAllocateModal(r)}
          >
            Allocate
          </Button>
          <Button size="sm" variant="secondary" onClick={() => openEditRoom(r)}>
            Edit
          </Button>
        </div>
      ),
    },
  ];

  const blockColumns: TableColumn<HostelBlockDto>[] = [
    {
      key: "block",
      header: "Hostel Block",
      render: (b) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{b.name}</p>
          <p className="text-xs text-[var(--text-secondary)]">{b.blockId}</p>
        </div>
      ),
    },
    {
      key: "node",
      header: "Campus Location",
      render: (b) => {
        if (!b.nodeId) {
          return <span className="text-xs text-[var(--text-secondary)]">Not linked</span>;
        }
        const n = nodeMap.get(b.nodeId);
        return (
          <span className="text-sm text-[var(--text-primary)]">
            {n ? n.name : "Linked location"}
          </span>
        );
      },
    },
    {
      key: "roomsCount",
      header: "Rooms",
      render: (b) => (
        <span className="text-sm text-[var(--text-primary)]">
          {rooms.filter((r) => r.blockId === b.blockId).length}
        </span>
      ),
    },
    {
      key: "active",
      header: "Status",
      render: (b) => (
        <Badge variant={b.active ? "success" : "neutral"}>
          {b.active ? "Active" : "Inactive"}
        </Badge>
      ),
    },
    {
      key: "actions",
      header: "Actions",
      className: "text-right",
      render: (b) => (
        <div className="flex justify-end gap-2">
          <Button
            size="sm"
            variant="secondary"
            onClick={() => {
              setLinkBlockTarget(b);
              setSelectedNodeId(b.nodeId);
            }}
          >
            Link Node
          </Button>
          <Button
            size="sm"
            variant={b.active ? "danger" : "primary"}
            onClick={() => setBlockToggleTarget({ block: b, nextActive: !b.active })}
          >
            {b.active ? "Deactivate" : "Activate"}
          </Button>
        </div>
      ),
    },
  ];

  const transferColumns: TableColumn<RoomTransferDto>[] = [
    {
      key: "student",
      header: "Student",
      render: (t) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">
            {studentLabelMap.get(t.studentId)?.label ?? t.studentId}
          </p>
          <p className="text-xs text-[var(--text-secondary)]">{t.transferId}</p>
        </div>
      ),
    },
    {
      key: "route",
      header: "Requested Move",
      render: (t) => (
        <div className="text-xs">
          <p className="text-[var(--text-secondary)]">From: {formatRoomDisplay(t.fromRoomId)}</p>
          <p className="font-medium text-[var(--text-primary)]">
            To: {formatRoomDisplay(t.toRoomId)}
          </p>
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
    {
      key: "created",
      header: "Requested",
      render: (t) => (
        <span className="text-xs text-[var(--text-secondary)]">
          {formatDateTimeIST(t.createdAt)}
        </span>
      ),
    },
    {
      key: "actions",
      header: "Review",
      className: "text-right",
      render: (t) =>
        t.status === "Pending" ? (
          <div className="flex justify-end gap-2">
            <Button size="sm" onClick={() => openTransferDecision(t, true)}>
              Approve
            </Button>
            <Button size="sm" variant="danger" onClick={() => openTransferDecision(t, false)}>
              Reject
            </Button>
          </div>
        ) : (
          <span className="text-xs text-[var(--text-secondary)]">
            {t.decidedBy ? `By ${t.decidedBy}` : "Closed"}
          </span>
        ),
    },
  ];

  const historyColumns: TableColumn<RoomAllocationDto>[] = [
    {
      key: "id",
      header: "Allocation ID",
      render: (a) => <span className="font-medium text-[var(--text-heading)]">{a.allocationId}</span>,
    },
    {
      key: "student",
      header: "Student",
      render: (a) => (
        <span className="text-sm text-[var(--text-primary)]">
          {studentLabelMap.get(a.studentId)?.label ?? a.studentId}
        </span>
      ),
    },
    {
      key: "room",
      header: "Room",
      render: (a) => <span className="text-sm">{formatRoomDisplay(a.roomId)}</span>,
    },
    {
      key: "start",
      header: "Allocated On",
      render: (a) => (
        <span className="text-xs text-[var(--text-secondary)]">{formatDateTimeIST(a.startAt)}</span>
      ),
    },
    {
      key: "end",
      header: "Vacated On",
      render: (a) => (
        <span className="text-xs text-[var(--text-secondary)]">
          {a.endAt > 0 ? formatDateTimeIST(a.endAt) : "Currently active"}
        </span>
      ),
    },
    {
      key: "status",
      header: "Status",
      render: (a) => (
        <Badge variant={a.active ? "success" : "neutral"}>
          {a.active ? "Active" : "Ended"}
        </Badge>
      ),
    },
  ];

  const pendingTransfersCount = useMemo(
    () => transfers.filter((t) => t.status === "Pending").length,
    [transfers]
  );

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">
            Rooms, Blocks & Transfers
          </h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Manage hostel blocks, room capacities, student bed allocations, and room transfer approvals.
          </p>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          <Button variant="secondary" size="sm" onClick={() => void loadAll()}>
            Refresh
          </Button>
          <Button variant="secondary" size="sm" onClick={() => setCreateBlockOpen(true)}>
            <Building2 className="h-4 w-4" aria-hidden="true" />
            Add Block
          </Button>
          <Button size="sm" onClick={openCreateRoom} disabled={blocks.length === 0}>
            <Plus className="h-4 w-4" aria-hidden="true" />
            Add Room
          </Button>
        </div>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading rooms" message={errorMsg} />}

      {/* Navigation Tabs */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        {(
          [
            { key: "rooms", label: `Rooms (${rooms.length})` },
            { key: "blocks", label: `Hostel Blocks (${blocks.length})` },
            { key: "transfers", label: `Transfer Requests (${pendingTransfersCount} pending)` },
            { key: "history", label: `Allocation History (${allocations.length})` },
          ] as { key: TabKey; label: string }[]
        ).map((tab) => (
          <button
            key={tab.key}
            type="button"
            onClick={() => setActiveTab(tab.key)}
            className={`rounded-lg px-3.5 py-1.5 text-sm font-medium cursor-pointer transition-colors ${
              activeTab === tab.key
                ? "bg-[var(--brand-primary)] text-white"
                : "text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)]"
            }`}
          >
            {tab.label}
          </button>
        ))}
      </div>

      {activeTab === "rooms" && (
        <div className="space-y-4">
          <div className="grid grid-cols-1 gap-3 sm:grid-cols-3">
            <Input
              label="Search room"
              placeholder="Room number, ID, or block..."
              value={roomSearch}
              onChange={(e) => setRoomSearch(e.target.value)}
            />
            <Select
              label="Hostel block"
              value={blockFilter}
              onChange={(e) => setBlockFilter(e.target.value)}
              options={[
                { value: "", label: "All blocks" },
                ...blocks.map((b) => ({
                  value: b.blockId,
                  label: `${b.name} (${b.blockId})`,
                })),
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
                <span>Show only available rooms</span>
              </label>
            </div>
          </div>
          <DataTable
            columns={roomColumns}
            data={filteredRooms}
            rowKey={(r) => r.roomId}
            loading={loading}
            emptyTitle="No rooms found"
            emptyDescription="Create a hostel block first, then add rooms or clear active filters."
          />
        </div>
      )}

      {activeTab === "blocks" && (
        <div className="space-y-3">
          <p className="text-xs text-[var(--text-secondary)]">
            You can link each block to an existing campus location node for future maintenance route planning.
          </p>
          <DataTable
            columns={blockColumns}
            data={blocks}
            rowKey={(b) => b.blockId}
            loading={loading}
            emptyTitle="No hostel blocks"
            emptyDescription="Add your first hostel block to begin creating rooms."
          />
        </div>
      )}

      {activeTab === "transfers" && (
        <div className="space-y-4">
          <div className="max-w-xs">
            <Select
              label="Transfer filter"
              value={transferFilter}
              onChange={(e) => setTransferFilter(e.target.value as "pending" | "all")}
              options={[
                { value: "pending", label: "Pending requests" },
                { value: "all", label: "All transfer requests" },
              ]}
            />
          </div>
          <DataTable
            columns={transferColumns}
            data={transfers}
            rowKey={(t) => t.transferId}
            loading={loading}
            emptyTitle="No transfer requests"
            emptyDescription="Student room transfer requests will appear here for review."
          />
        </div>
      )}

      {activeTab === "history" && (
        <DataTable
          columns={historyColumns}
          data={allocations}
          rowKey={(a) => a.allocationId}
          loading={loading}
          emptyTitle="No allocation history"
          emptyDescription="Room assignments and past vacations will appear here chronologically."
        />
      )}

      {/* Create Block Modal */}
      <Modal
        open={createBlockOpen}
        title="Add Hostel Block"
        onClose={() => !creatingBlock && setCreateBlockOpen(false)}
      >
        <form onSubmit={(e) => void handleCreateBlock(e)} className="space-y-4">
          <Input
            label="Block Name"
            required
            value={newBlockName}
            onChange={(e) => setNewBlockName(e.target.value)}
            placeholder="e.g., Block A - Boys Hostel"
          />
          <div className="flex justify-end gap-2">
            <Button
              type="button"
              variant="secondary"
              disabled={creatingBlock}
              onClick={() => setCreateBlockOpen(false)}
            >
              Cancel
            </Button>
            <Button type="submit" loading={creatingBlock}>
              Create Block
            </Button>
          </div>
        </form>
      </Modal>

      {/* Link Block Campus Node Modal */}
      <Modal
        open={linkBlockTarget !== null}
        title="Associate Campus Location Node"
        onClose={() => !linkingNode && setLinkBlockTarget(null)}
      >
        {linkBlockTarget && (
          <form onSubmit={(e) => void handleLinkNode(e)} className="space-y-4">
            <p className="text-sm text-[var(--text-secondary)]">
              Block: <span className="font-medium text-[var(--text-heading)]">{linkBlockTarget.name}</span>
            </p>
            {campusNodes.length > 0 ? (
              <Select
                label="Campus Location Node"
                value={selectedNodeId}
                onChange={(e) => setSelectedNodeId(e.target.value)}
                options={[
                  { value: "", label: "Unlinked (no campus node)" },
                  ...campusNodes.map((n) => ({
                    value: n.nodeId,
                    label: `${n.name} — ${n.type}`,
                  })),
                ]}
              />
            ) : (
              <AlertBanner
                variant="info"
                title="No campus locations configured yet"
                message="Add locations in Campus Routes first, then return here to associate this hostel block with a location."
                action={
                  <Link
                    to="/warden/routes"
                    className="text-xs font-semibold text-[var(--brand-primary)] hover:underline whitespace-nowrap"
                  >
                    Open Campus Routes
                  </Link>
                }
              />
            )}
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={linkingNode}
                onClick={() => setLinkBlockTarget(null)}
              >
                Cancel
              </Button>
              {campusNodes.length > 0 && (
                <Button type="submit" loading={linkingNode}>
                  Save Link
                </Button>
              )}
            </div>
          </form>
        )}
      </Modal>

      {/* Toggle Block Active Confirmation */}
      <ConfirmationDialog
        open={blockToggleTarget !== null}
        title={blockToggleTarget?.nextActive ? "Activate Block?" : "Deactivate Block?"}
        message={
          blockToggleTarget
            ? blockToggleTarget.nextActive
              ? `Reactivate ${blockToggleTarget.block.name} (${blockToggleTarget.block.blockId})?`
              : `Deactivate ${blockToggleTarget.block.name}? Deactivation is blocked if active/occupied rooms or pending transfers exist.`
            : ""
        }
        confirmLabel={blockToggleTarget?.nextActive ? "Activate" : "Deactivate"}
        danger={!blockToggleTarget?.nextActive}
        loading={togglingBlock}
        onConfirm={() => void handleToggleBlockActive()}
        onCancel={() => !togglingBlock && setBlockToggleTarget(null)}
      />

      {/* Create Room Modal */}
      <Modal
        open={createRoomOpen}
        title="Add Hostel Room"
        onClose={() => !creatingRoom && setCreateRoomOpen(false)}
      >
        <form onSubmit={(e) => void handleCreateRoom(e)} className="space-y-4">
          <Select
            label="Hostel Block"
            value={roomBlockId}
            onChange={(e) => setRoomBlockId(e.target.value)}
            options={blocks.map((b) => ({
              value: b.blockId,
              label: `${b.name} (${b.blockId})${b.active ? "" : " — Inactive"}`,
            }))}
          />
          <Input
            label="Room Number"
            required
            value={roomNumberInput}
            onChange={(e) => setRoomNumberInput(e.target.value)}
            placeholder="e.g., 101"
          />
          <Select
            label="Room Type / Bed Capacity"
            value={roomCapacityInput}
            onChange={(e) => setRoomCapacityInput(e.target.value)}
            options={ROOM_CAPACITY_OPTIONS}
          />
          <p className="text-xs text-[var(--text-secondary)]">
            Selected: {formatCapacityLabel(Number.parseInt(roomCapacityInput, 10) || 1)}
          </p>
          <div className="flex justify-end gap-2">
            <Button
              type="button"
              variant="secondary"
              disabled={creatingRoom}
              onClick={() => setCreateRoomOpen(false)}
            >
              Cancel
            </Button>
            <Button type="submit" loading={creatingRoom}>
              Create Room
            </Button>
          </div>
        </form>
      </Modal>

      {/* Edit Room Modal (each action triggers a single-field PATCH) */}
      <Modal
        open={editRoomTarget !== null}
        title={editRoomTarget ? `Edit Room ${editRoomTarget.roomNumber} (${editRoomTarget.roomId})` : "Edit Room"}
        onClose={() => !savingRoomField && setEditRoomTarget(null)}
      >
        {editRoomTarget && (
          <div className="space-y-5">
            <div className="space-y-2 border-b border-[var(--border-subtle)] pb-4">
              <div className="flex items-end gap-2">
                <div className="flex-1">
                  <Select
                    label="Room Type / Bed Capacity"
                    value={editCapacity}
                    onChange={(e) => setEditCapacity(e.target.value)}
                    options={ROOM_CAPACITY_OPTIONS.map((opt) => {
                      const valNum = Number(opt.value);
                      const disabled = valNum < editRoomTarget.occupiedCount;
                      return {
                        value: opt.value,
                        label: disabled ? `${opt.label} (Occupied: ${editRoomTarget.occupiedCount})` : opt.label,
                        disabled,
                      };
                    })}
                  />
                </div>
                <Button
                  size="sm"
                  loading={savingRoomField === "capacity"}
                  disabled={savingRoomField !== null}
                  onClick={() => void handleSingleRoomUpdate("capacity")}
                >
                  Save Capacity
                </Button>
              </div>
              <p className="text-xs text-[var(--text-secondary)]">
                Current room: {formatCapacityLabel(editRoomTarget.capacity)} • {editRoomTarget.occupiedCount} occupied
              </p>
            </div>

            <div className="space-y-2 border-b border-[var(--border-subtle)] pb-4">
              <div className="flex items-end gap-2">
                <div className="flex-1">
                  <Input
                    label="Room Number"
                    value={editRoomNumber}
                    onChange={(e) => setEditRoomNumber(e.target.value)}
                  />
                </div>
                <Button
                  size="sm"
                  loading={savingRoomField === "roomNumber"}
                  disabled={savingRoomField !== null}
                  onClick={() => void handleSingleRoomUpdate("roomNumber")}
                >
                  Save Number
                </Button>
              </div>
            </div>

            <div className="flex items-center justify-between gap-3">
              <div>
                <p className="text-sm font-medium text-[var(--text-heading)]">Room Status</p>
                <p className="text-xs text-[var(--text-secondary)]">
                  Currently {editRoomTarget.active ? "active" : "inactive"}. Empty rooms with no pending transfers can be deactivated.
                </p>
              </div>
              <Button
                size="sm"
                variant={editRoomTarget.active ? "danger" : "primary"}
                loading={savingRoomField === "active"}
                disabled={savingRoomField !== null}
                onClick={() => void handleSingleRoomUpdate("active", !editRoomTarget.active)}
              >
                {editRoomTarget.active ? "Deactivate" : "Activate"}
              </Button>
            </div>
          </div>
        )}
      </Modal>

      {/* Allocate Student Modal */}
      <Modal
        open={allocateTargetRoom !== null}
        title="Allocate Student to Room"
        onClose={() => !allocating && setAllocateTargetRoom(null)}
      >
        {allocateTargetRoom && (
          <form onSubmit={(e) => void handleAllocateStudent(e)} className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-sm">
              <p className="font-medium text-[var(--text-heading)]">
                {blockMap.get(allocateTargetRoom.blockId)?.name ?? allocateTargetRoom.blockId} — Room{" "}
                {allocateTargetRoom.roomNumber}
              </p>
              <p className="text-xs text-[var(--text-secondary)]">
                {allocateTargetRoom.availableBeds} bed(s) available
              </p>
            </div>

            {eligibleUnallocatedStudents.length === 0 ? (
              <AlertBanner
                variant="info"
                message="All approved active students currently have a room allocation."
              />
            ) : (
              <Select
                label="Select Eligible Student"
                value={allocateStudentId}
                onChange={(e) => setAllocateStudentId(e.target.value)}
                options={eligibleUnallocatedStudents.map((s) => ({
                  value: s.studentId,
                  label: studentLabelMap.get(s.studentId)?.label ?? s.studentId,
                }))}
              />
            )}

            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={allocating}
                onClick={() => setAllocateTargetRoom(null)}
              >
                Cancel
              </Button>
              <Button
                type="submit"
                loading={allocating}
                disabled={eligibleUnallocatedStudents.length === 0}
              >
                Allocate Bed
              </Button>
            </div>
          </form>
        )}
      </Modal>

      {/* Vacate Confirmation */}
      <ConfirmationDialog
        open={vacateTarget !== null}
        title="Vacate Student Room?"
        message={
          vacateTarget
            ? `End the room allocation for ${vacateTarget.studentLabel} in room ${vacateTarget.roomLabel}? Any pending transfer request for this student will be resolved accordingly.`
            : ""
        }
        confirmLabel="Vacate Room"
        danger
        loading={vacating}
        onConfirm={() => void handleConfirmVacate()}
        onCancel={() => !vacating && setVacateTarget(null)}
      />

      {/* Transfer Approval / Rejection Modal */}
      <Modal
        open={transferDecisionTarget !== null}
        title={
          transferDecisionTarget?.approve
            ? "Approve Room Transfer"
            : "Reject Room Transfer"
        }
        onClose={() => !decidingTransfer && setTransferDecisionTarget(null)}
      >
        {transferDecisionTarget && (
          <form onSubmit={(e) => void handleDecideTransfer(e)} className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-xs space-y-1">
              <p className="font-medium text-sm text-[var(--text-heading)]">
                {studentLabelMap.get(transferDecisionTarget.transfer.studentId)?.label ??
                  transferDecisionTarget.transfer.studentId}
              </p>
              <p className="text-[var(--text-secondary)]">
                From: {formatRoomDisplay(transferDecisionTarget.transfer.fromRoomId)}
              </p>
              <p className="text-[var(--text-primary)]">
                To: {formatRoomDisplay(transferDecisionTarget.transfer.toRoomId)}
              </p>
              <p className="text-[var(--text-secondary)]">
                Reason: {transferDecisionTarget.transfer.reason}
              </p>
            </div>

            <Textarea
              label={
                transferDecisionTarget.approve
                  ? "Decision Note (Optional)"
                  : "Rejection Reason (Required)"
              }
              required={!transferDecisionTarget.approve}
              value={decisionNote}
              onChange={(e) => setDecisionNote(e.target.value)}
              placeholder={
                transferDecisionTarget.approve
                  ? "Optional remark for the student"
                  : "Explain why this transfer request cannot be approved"
              }
            />

            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={decidingTransfer}
                onClick={() => setTransferDecisionTarget(null)}
              >
                Cancel
              </Button>
              <Button
                type="submit"
                variant={transferDecisionTarget.approve ? "primary" : "danger"}
                loading={decidingTransfer}
              >
                {transferDecisionTarget.approve ? "Approve Transfer" : "Reject Transfer"}
              </Button>
            </div>
          </form>
        )}
      </Modal>
    </div>
  );
}
