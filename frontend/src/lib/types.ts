export type Role = 'admin' | 'user';
export type ViewName = 'devices' | 'users' | 'print';

export interface User {
  user_name: string;
  display_name: string;
  role: Role;
  must_change_password: boolean;
  locked_until?: string;
  created_at?: string;
  updated_at?: string;
}

export interface Bootstrap {
  user: User;
  version: string;
  schema_version: number;
  data_dir: string;
  company_name: string;
  company_name_print: string;
  company_name_is_default: boolean;
  company_name_max_width: number;
  company_logo_url: string;
  company_logo_updated_at: string;
}

export interface Device {
  id: number;
  dev_name: string;
  location: string;
  control_range: string;
  phone: string;
  created_at: string;
  updated_at: string;
  version: number;
  updated_by: string;
}

export interface DeviceInput {
  dev_name: string;
  location: string;
  control_range: string;
  phone: string;
  version?: number;
}

export interface DeviceFilters {
  keyword: string;
  field: '' | 'dev_name' | 'location' | 'control_range' | 'phone';
  name: string;
  location: string;
}

export interface DevicePage {
  items: Device[];
  total: number;
  total_all: number;
  page: number;
  page_size: number;
}

export interface DeviceOptions {
  names: string[];
  locations: string[];
}

export interface ConflictBody {
  error: 'conflict';
  message: string;
  fields: string[];
  current: Device;
  current_version: number;
  updated_by: string;
  updated_at: string;
}

export interface ImportReport {
  imported: number;
  skipped_empty: number;
  skipped_invalid: number;
  invalid_rows: number[];
  duplicates: number;
  truncated: number;
}

export interface BackupEntry {
  name: string;
  bytes: number;
  created_at: string;
}

export interface CompanySettings {
  company_name: string;
  company_name_print: string;
  company_name_width: number;
  company_name_max_width: number;
  is_default: boolean;
}

export interface LogoUploadResult {
  logo_url: string;
  format: 'png' | 'jpeg';
  width: number;
  height: number;
  low_resolution: boolean;
  aspect_warning: boolean;
  updated_at: string;
  message: string;
}

export interface FontSpec {
  name: string;
  url: string;
  bytes: number;
  sha256: string;
}

export interface FontCoverage {
  available: boolean;
  count: number;
  ranges: Array<[number, number]>;
  fonts: FontSpec[];
}

export interface PrintCards {
  items: Device[];
  total: number;
  truncated: boolean;
  print_limit: number;
  company_name: string;
}
