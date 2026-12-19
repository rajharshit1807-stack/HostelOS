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

export interface MealDemandSummaryDto {
  mealDate: string;
  meal: "Breakfast" | "Lunch" | "Dinner";
  enabled: boolean;
  finalized: boolean;
  demandBasis: string;
  eligibleResidents: number;
  manualOptOuts: number;
  leaveExclusions: number;
  bothExcluded: number;
  totalExcluded: number;
  expectedCount: number;
  cutoffAt: number;
  cutoffAtUtc: string;
  serviceAt: number;
  serviceAtUtc: string;
  finalisedAt: number;
  finalisedAtUtc: string;
}

export interface MealCountRecordDto {
  mealDate: string;
  meal: "Breakfast" | "Lunch" | "Dinner";
  finalCount: number;
  demandBasis: string;
  cutoffAt: number;
  cutoffAtUtc: string;
  finalisedAt: number;
  finalisedAtUtc: string;
}

export interface RouteStepDto {
  nodeId: string;
  name: string;
  type: string;
  cumulativeDistanceMetres: number;
}

export interface ShortestPathResultDto {
  success: boolean;
  reachable: boolean;
  sourceNodeId: string;
  destinationNodeId: string;
  totalDistanceMetres: number;
  distanceUnit: string;
  errorMessage: string;
  path: RouteStepDto[];
}

export interface CategoryCountMetricDto {
  category: string;
  count: number;
}

export interface ComplaintAnalyticsDto {
  generatedAt: number;
  generatedAtUtc: string;
  fromAt: number;
  toAt: number;
  categoryFilter: string;
  priorityFilter: string;
  blockFilter: string;
  totalComplaints: number;
  pendingComplaints: number;
  inProgressComplaints: number;
  resolvedComplaints: number;
  escalatedOverdueComplaints: number;
  p1Count: number;
  p2Count: number;
  p3Count: number;
  p4Count: number;
  categoryBreakdown: CategoryCountMetricDto[];
  hasResolutionRate: boolean;
  resolutionRatePercent: number | null;
  resolutionRateDisplay: string;
  reliableResolvedCount: number;
  hasMeanResolutionMinutes: boolean;
  meanResolutionMinutes: number | null;
  meanResolutionDisplay: string;
  hasOnTimeResolutionRate: boolean;
  onTimeResolutionRatePercent: number | null;
  onTimeResolutionDisplay: string;
}

export interface RoomAnalyticsDto {
  generatedAt: number;
  generatedAtUtc: string;
  totalBlocks: number;
  activeBlocks: number;
  totalRooms: number;
  activeRooms: number;
  inactiveRooms: number;
  totalActiveCapacity: number;
  occupiedBeds: number;
  availableBeds: number;
  fullyOccupiedRooms: number;
  partiallyOccupiedRooms: number;
  vacantRooms: number;
  hasOccupancyRate: boolean;
  occupancyRatePercent: number | null;
  occupancyRateDisplay: string;
}

export interface MealAnalyticsRowDto {
  mealDate: string;
  meal: "Breakfast" | "Lunch" | "Dinner";
  enabled: boolean;
  finalized: boolean;
  demandBasis: string;
  eligibleResidents: number;
  expectedAttending: number;
  manualOptOuts: number;
  leaveExclusions: number;
  bothExcluded: number;
  totalExcluded: number;
  hasParticipationRate: boolean;
  participationRatePercent: number | null;
  participationRateDisplay: string;
}

export interface MessAnalyticsDto {
  generatedAt: number;
  generatedAtUtc: string;
  fromDate: string;
  toDate: string;
  note: string;
  mealRows: MealAnalyticsRowDto[];
}

export interface LeaveAnalyticsDto {
  generatedAt: number;
  generatedAtUtc: string;
  fromAt: number;
  toAt: number;
  totalRequests: number;
  pendingRequests: number;
  approvedRequests: number;
  rejectedRequests: number;
  cancelledRequests: number;
  currentlyOnApprovedLeave: number;
  upcomingApprovedLeaves: number;
}
