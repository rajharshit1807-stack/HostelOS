import { apiFetch } from "./client";
import type {
  ApiMessageResponse,
  CampusEdgeDto,
  CampusNodeDto,
  HostelBlockDto,
  RoomAllocationDto,
  RoomAvailabilityDto,
  RoomTransferDto,
  RoomWardenDto,
} from "../types/api";

export interface MyRoomResponse {
  ok: boolean;
  hasRoom: boolean;
  roomDisplay: string;
  roomId: string;
  blockNodeId?: string;
  allocations: RoomAllocationDto[];
  transfers: RoomTransferDto[];
}

export type SingleRoomPatch =
  | { capacity: number }
  | { roomNumber: string }
  | { active: boolean };

export async function listBlocks(): Promise<HostelBlockDto[]> {
  const res = await apiFetch<{ ok: boolean; blocks: HostelBlockDto[] }>("/api/blocks");
  return res.blocks;
}

export async function createBlock(name: string): Promise<ApiMessageResponse & { blockId: string }> {
  return apiFetch<ApiMessageResponse & { blockId: string }>("/api/blocks", {
    method: "POST",
    body: { name },
  });
}

export async function linkBlockToNode(
  blockId: string,
  nodeId: string
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/blocks/${encodeURIComponent(blockId)}/node`,
    {
      method: "PATCH",
      body: { nodeId },
    }
  );
}

export async function setBlockActive(
  blockId: string,
  active: boolean
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/blocks/${encodeURIComponent(blockId)}/active`,
    {
      method: "PATCH",
      body: { active },
    }
  );
}

export async function listCampusNodes(): Promise<{
  nodes: CampusNodeDto[];
  edges: CampusEdgeDto[];
}> {
  const res = await apiFetch<{ ok: boolean; nodes: CampusNodeDto[]; edges: CampusEdgeDto[] }>(
    "/api/campus"
  );
  return { nodes: res.nodes, edges: res.edges };
}

export async function listPublicRooms(filters?: {
  onlyAvailable?: boolean;
  block?: string;
  roomNumber?: string;
  minCapacity?: number;
}): Promise<RoomAvailabilityDto[]> {
  const params = new URLSearchParams();
  params.set("view", "public");
  if (filters?.onlyAvailable) params.set("onlyAvailable", "true");
  if (filters?.block?.trim()) params.set("block", filters.block.trim());
  if (filters?.roomNumber?.trim()) params.set("roomNumber", filters.roomNumber.trim());
  if (filters?.minCapacity && filters.minCapacity > 0) {
    params.set("minCapacity", String(filters.minCapacity));
  }
  const res = await apiFetch<{ ok: boolean; rooms: RoomAvailabilityDto[] }>(
    `/api/rooms?${params.toString()}`
  );
  return res.rooms;
}

export async function listWardenRooms(filters?: {
  onlyAvailable?: boolean;
  block?: string;
  roomNumber?: string;
  minCapacity?: number;
}): Promise<RoomWardenDto[]> {
  const params = new URLSearchParams();
  if (filters?.onlyAvailable) params.set("onlyAvailable", "true");
  if (filters?.block?.trim()) params.set("block", filters.block.trim());
  if (filters?.roomNumber?.trim()) params.set("roomNumber", filters.roomNumber.trim());
  if (filters?.minCapacity && filters.minCapacity > 0) {
    params.set("minCapacity", String(filters.minCapacity));
  }
  const query = params.toString();
  const res = await apiFetch<{ ok: boolean; rooms: RoomWardenDto[] }>(
    query ? `/api/rooms?${query}` : "/api/rooms"
  );
  return res.rooms;
}

export async function getMyRoom(): Promise<MyRoomResponse> {
  return apiFetch<MyRoomResponse>("/api/rooms/my");
}

export async function createRoom(payload: {
  blockId: string;
  roomNumber: string;
  capacity: number;
}): Promise<ApiMessageResponse & { roomId: string }> {
  return apiFetch<ApiMessageResponse & { roomId: string }>("/api/rooms", {
    method: "POST",
    body: payload,
  });
}

export async function updateRoomSingleField(
  roomId: string,
  patch: SingleRoomPatch
): Promise<ApiMessageResponse> {
  // Backend strictly requires exactly one editable field per PATCH request
  return apiFetch<ApiMessageResponse>(
    `/api/rooms/${encodeURIComponent(roomId)}`,
    {
      method: "PATCH",
      body: patch,
    }
  );
}

export async function allocateStudentToRoom(payload: {
  studentId: string;
  roomId: string;
}): Promise<ApiMessageResponse & { allocationId: string }> {
  return apiFetch<ApiMessageResponse & { allocationId: string }>("/api/allocations", {
    method: "POST",
    body: payload,
  });
}

export async function vacateStudentRoom(studentId: string): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/allocations/${encodeURIComponent(studentId)}`,
    {
      method: "DELETE",
    }
  );
}

export async function getAllocationAuditHistory(): Promise<{
  allocations: RoomAllocationDto[];
  transfers: RoomTransferDto[];
}> {
  const res = await apiFetch<{
    ok: boolean;
    allocations: RoomAllocationDto[];
    transfers: RoomTransferDto[];
  }>("/api/allocations/history");
  return { allocations: res.allocations, transfers: res.transfers };
}

export async function listTransfers(
  status: "pending" | "all" = "all"
): Promise<RoomTransferDto[]> {
  const res = await apiFetch<{ ok: boolean; transfers: RoomTransferDto[] }>(
    `/api/transfers?status=${encodeURIComponent(status)}`
  );
  return res.transfers;
}

export async function submitTransferRequest(payload: {
  toRoomId: string;
  reason: string;
}): Promise<ApiMessageResponse & { transferId: string }> {
  return apiFetch<ApiMessageResponse & { transferId: string }>("/api/transfers", {
    method: "POST",
    body: payload,
  });
}

export async function decideTransferRequest(
  transferId: string,
  payload: { approve: boolean; note?: string }
): Promise<ApiMessageResponse> {
  const body: { approve: boolean; note?: string } = { approve: payload.approve };
  if (payload.note && payload.note.trim().length > 0) {
    body.note = payload.note.trim();
  }
  return apiFetch<ApiMessageResponse>(
    `/api/transfers/${encodeURIComponent(transferId)}/decision`,
    {
      method: "PATCH",
      body,
    }
  );
}
