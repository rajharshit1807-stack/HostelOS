export type UserRole = "Student" | "Warden";
export type ApprovalStatus = "Pending" | "Approved" | "Rejected";

export interface HealthResponse {
  ok: boolean;
  status: string;
  service: string;
  bootstrapped: boolean;
  requiresCliSetup: boolean;
}

export interface ApiErrorEnvelope {
  ok: false;
  code: string;
  error: string;
}

export interface ApiMessageResponse {
  ok: boolean;
  message: string;
}

export interface PublicUserView {
  userId: string;
  name: string;
  role: UserRole;
  approvalStatus: ApprovalStatus;
  active: boolean;
  createdAt: number;
  createdAtUtc: string;
}

export interface StudentProfile {
  studentId: string;
  userId: string;
  rollNumber: string;
  preferredRoomId: string;
}

export interface LoginResponse {
  ok: boolean;
  message: string;
  role: UserRole;
  csrfToken: string;
  expiresAt: number;
  expiresAtUtc: string;
  user: PublicUserView;
  student?: StudentProfile;
}

export interface MeResponse {
  ok: boolean;
  user: PublicUserView;
  hasStudent: boolean;
  student?: StudentProfile;
}

export interface RegisterStudentPayload {
  name: string;
  rollNumber: string;
  password: string;
  preferredRoomId?: string;
}

export interface RegisterStudentResponse {
  ok: boolean;
  message: string;
  userId: string;
  studentId: string;
  approvalStatus: "Pending";
}

export interface ComplaintDto {
  complaintId: string;
  studentId: string;
  roomNumber: string;
  category: "Electrical" | "Plumbing" | "Furniture" | "Cleaning";
  issue: string;
  description: string;
  priority: "P1" | "P2" | "P3" | "P4";
  status: "Pending" | "In Progress" | "Resolved";
  safetyHazard: boolean;
  needsWardenReview: boolean;
  resolutionNotes: string;
  priorityChangeReason: string;
  createdAt: number;
  createdAtUtc: string;
  warningAt: number;
  warningAtUtc: string;
  deadlineAt: number;
  deadlineAtUtc: string;
  startedAt: number;
  startedAtUtc: string;
  resolvedAt: number;
  resolvedAtUtc: string;
  updatedAt: number;
  updatedAtUtc: string;
  approachingDeadline: boolean;
  escalated: boolean;
  missedDeadline: boolean;
  overdueSeconds: number;
  resolutionDurationSeconds: number;
  deadlineState: string;
  safetyInstructions?: string;
}

export interface ComplaintEventDto {
  eventId: string;
  complaintId: string;
  actorId: string;
  eventType: string;
  oldValue: string;
  newValue: string;
  reason: string;
  createdAt: number;
  createdAtUtc: string;
}

export interface HostelBlockDto {
  blockId: string;
  name: string;
  nodeId: string;
  active: boolean;
}

export interface RoomAvailabilityDto {
  roomId: string;
  blockId: string;
  blockName: string;
  roomNumber: string;
  capacity: number;
  occupiedCount: number;
  availableBeds: number;
  active: boolean;
}

export interface RoomWardenDto {
  roomId: string;
  blockId: string;
  roomNumber: string;
  capacity: number;
  occupiedCount: number;
  availableBeds: number;
  active: boolean;
  occupantIds: string[];
}

export interface RoomAllocationDto {
  allocationId: string;
  studentId: string;
  roomId: string;
  startAt: number;
  startAtUtc: string;
  endAt: number;
  endAtUtc: string;
  active: boolean;
}

export interface RoomTransferDto {
  transferId: string;
  studentId: string;
  fromRoomId: string;
  toRoomId: string;
  reason: string;
  status: "Pending" | "Approved" | "Rejected";
  createdAt: number;
  createdAtUtc: string;
  decidedAt: number;
  decidedAtUtc: string;
  decidedBy: string;
  decisionNote: string;
}

export interface MessMenuEntryDto {
  weekday: string;
  meal: "Breakfast" | "Lunch" | "Dinner";
  menuText: string;
  enabled: boolean;
}

export interface MealDeadlineDto {
  meal: "Breakfast" | "Lunch" | "Dinner";
  cutoffTime: string;
  dayOffset: number;
  serviceTime: string;
}

export interface MealPreferenceDto {
  studentId: string;
  mealDate: string;
  meal: "Breakfast" | "Lunch" | "Dinner";
  attending: boolean;
  updatedAt: number;
  updatedAtUtc: string;
}

export interface LeaveRequestDto {
  leaveId: string;
  studentId: string;
  departureAt: number;
  departureAtUtc: string;
  returnAt: number;
  returnAtUtc: string;
  reason: string;
  status: "Pending" | "Approved" | "Rejected" | "Cancelled";
  createdAt: number;
  createdAtUtc: string;
  updatedAt: number;
  updatedAtUtc: string;
  decidedAt: number;
  decidedAtUtc: string;
  decidedBy: string;
  decisionNote: string;
}

export interface CampusNodeDto {
  nodeId: string;
  name: string;
  type: string;
}

export interface CampusEdgeDto {
  fromNodeId: string;
  toNodeId: string;
  distanceMetres: number;
}

export interface HostelOverviewDto {
  generatedAt: number;
  generatedAtUtc: string;
  totalApprovedActiveStudents: number;
  pendingStudentRegistrations: number;
  totalActiveBedCapacity: number;
  occupiedBeds: number;
  availableBeds: number;
  hasOccupancyRate: boolean;
  occupancyRatePercent: number | null;
  occupancyRateDisplay: string;
  totalComplaints: number;
  pendingComplaints: number;
  criticalActiveComplaints: number;
  escalatedComplaints: number;
  messSummaryDate: string;
  messEligibleResidents: number;
  messEstimatedMealsTotal: number;
  messDemandNote: string;
  hasMessParticipationRate: boolean;
  messParticipationRatePercent: number | null;
  messParticipationRateDisplay: string;
  pendingLeaveRequests: number;
  studentsCurrentlyOnLeave: number;
}
